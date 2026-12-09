#include "overlay/scene_capture.h"

#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Security.Authorization.AppCapabilityAccess.h>
#include <wrl/client.h>

#include <algorithm>

#include "common/log.h"

namespace g3pad {

namespace wgc = winrt::Windows::Graphics::Capture;
namespace wdx = winrt::Windows::Graphics::DirectX;
using Microsoft::WRL::ComPtr;

struct SceneCapture::Impl {
  wdx::Direct3D11::IDirect3DDevice device{nullptr};
  wgc::GraphicsCaptureItem item{nullptr};
  wgc::Direct3D11CaptureFramePool pool{nullptr};
  wgc::GraphicsCaptureSession session{nullptr};
  winrt::Windows::Graphics::SizeInt32 size{};
  ComPtr<ID3D11Texture2D> tex;
};

SceneCapture::SceneCapture() : p_(std::make_unique<Impl>()) {}
SceneCapture::~SceneCapture() { stop(); }

bool SceneCapture::supported(std::string& why) {
  try {
    if (!wgc::GraphicsCaptureSession::IsSupported()) {
      why = "Windows.Graphics.Capture is not available";
      return false;
    }
    using winrt::Windows::Foundation::Metadata::ApiInformation;
    if (!ApiInformation::IsPropertyPresent(L"Windows.Graphics.Capture.GraphicsCaptureSession", L"IsBorderRequired")) {
      why = "this Windows version cannot capture without the yellow border";
      return false;
    }
    const auto status = wgc::GraphicsCaptureAccess::RequestAccessAsync(wgc::GraphicsCaptureAccessKind::Borderless).get();
    if (status != winrt::Windows::Security::Authorization::AppCapabilityAccess::AppCapabilityAccessStatus::Allowed) {
      why = "Windows did not allow borderless capture";
      return false;
    }
    return true;
  } catch (const winrt::hresult_error& e) {
    why = winrt::to_string(e.message());
    return false;
  } catch (...) {
    why = "unknown error";
    return false;
  }
}

bool SceneCapture::start(ID3D11Device* device, HWND window) {
  stop();
  try {
    ComPtr<IDXGIDevice> dxgi;
    winrt::check_hresult(device->QueryInterface(IID_PPV_ARGS(&dxgi)));
    winrt::com_ptr<::IInspectable> inspectable;
    winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgi.Get(), inspectable.put()));
    p_->device = inspectable.as<wdx::Direct3D11::IDirect3DDevice>();
    auto interop = winrt::get_activation_factory<wgc::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    winrt::check_hresult(
        interop->CreateForWindow(window, winrt::guid_of<wgc::GraphicsCaptureItem>(), winrt::put_abi(p_->item)));
    p_->size = p_->item.Size();
    p_->pool = wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(
        p_->device, wdx::DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, p_->size);
    p_->session = p_->pool.CreateCaptureSession(p_->item);
    p_->session.IsBorderRequired(false);
    try {
      p_->session.IsCursorCaptureEnabled(false);
    } catch (...) {
    }
    p_->session.StartCapture();
    return true;
  } catch (const winrt::hresult_error& e) {
    logf("Overlay: cannot capture the game window (%s)", winrt::to_string(e.message()).c_str());
  } catch (...) {
    logf("Overlay: cannot capture the game window");
  }
  stop();
  return false;
}

void SceneCapture::stop() {
  try {
    if (p_->session) p_->session.Close();
    if (p_->pool) p_->pool.Close();
  } catch (...) {
  }
  p_->session = nullptr;
  p_->pool = nullptr;
  p_->item = nullptr;
  p_->device = nullptr;
  p_->tex.Reset();
}

bool SceneCapture::running() const { return static_cast<bool>(p_->session); }

ID3D11Texture2D* SceneCapture::texture() const { return p_->tex.Get(); }

bool SceneCapture::update(ID3D11DeviceContext* ctx, const RECT& crop, bool& recreated) {
  recreated = false;
  if (!p_->pool) return p_->tex != nullptr;
  try {
    wgc::Direct3D11CaptureFrame latest{nullptr};
    while (auto f = p_->pool.TryGetNextFrame()) {  // only the newest frame matters
      if (latest) latest.Close();
      latest = f;
    }
    if (!latest) return p_->tex != nullptr;
    const auto content = latest.ContentSize();
    auto access = latest.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
    ComPtr<ID3D11Texture2D> src;
    winrt::check_hresult(access->GetInterface(IID_PPV_ARGS(&src)));
    D3D11_TEXTURE2D_DESC sd{};
    src->GetDesc(&sd);
    const LONG maxW = std::min<LONG>(content.Width, static_cast<LONG>(sd.Width));
    const LONG maxH = std::min<LONG>(content.Height, static_cast<LONG>(sd.Height));
    const LONG l = std::clamp<LONG>(crop.left, 0, maxW), t = std::clamp<LONG>(crop.top, 0, maxH);
    const LONG r = std::clamp<LONG>(crop.right, l, maxW), b = std::clamp<LONG>(crop.bottom, t, maxH);
    if (r - l >= 16 && b - t >= 16) {
      D3D11_TEXTURE2D_DESC td{};
      if (p_->tex) p_->tex->GetDesc(&td);
      if (!p_->tex || td.Width != static_cast<UINT>(r - l) || td.Height != static_cast<UINT>(b - t)) {
        D3D11_TEXTURE2D_DESC nd{};
        nd.Width = static_cast<UINT>(r - l);
        nd.Height = static_cast<UINT>(b - t);
        nd.MipLevels = 1;
        nd.ArraySize = 1;
        nd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        nd.SampleDesc.Count = 1;
        nd.Usage = D3D11_USAGE_DEFAULT;
        nd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Device> dev;
        src->GetDevice(&dev);
        p_->tex.Reset();
        winrt::check_hresult(dev->CreateTexture2D(&nd, nullptr, &p_->tex));
        recreated = true;
      }
      D3D11_BOX box{static_cast<UINT>(l), static_cast<UINT>(t), 0, static_cast<UINT>(r), static_cast<UINT>(b), 1};
      ctx->CopySubresourceRegion(p_->tex.Get(), 0, 0, 0, 0, src.Get(), 0, &box);
    }
    latest.Close();
    if (content.Width != p_->size.Width || content.Height != p_->size.Height) {  // the window was resized
      p_->size = content;
      p_->pool.Recreate(p_->device, wdx::DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, content);
    }
  } catch (...) {
  }
  return p_->tex != nullptr;
}

}  // namespace g3pad
