#include "overlay/overlay.h"

#include <dwmapi.h>
#include <dxgi1_3.h>

#include "common/log.h"

using Microsoft::WRL::ComPtr;

namespace g3pad {
namespace {
const wchar_t kClass[] = L"G3PadAdanosWheelOverlay";
constexpr UINT kWake = WM_APP + 1;
constexpr UINT kPrepare = WM_APP + 2;
constexpr UINT kUnprepare = WM_APP + 3;
constexpr UINT_PTR kIdleTimer = 1;
constexpr UINT kSwapFlags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;

struct FindCtx {
  DWORD pid;
  HWND skip;
  HWND best;
  long long area;
};
BOOL CALLBACK findBiggest(HWND h, LPARAM lp) {
  auto* c = reinterpret_cast<FindCtx*>(lp);
  DWORD pid = 0;
  GetWindowThreadProcessId(h, &pid);
  if (pid != c->pid || h == c->skip || !IsWindowVisible(h)) return TRUE;
  RECT r;
  GetClientRect(h, &r);
  long long a = static_cast<long long>(r.right) * r.bottom;
  if (a > c->area) {
    c->area = a;
    c->best = h;
  }
  return TRUE;
}
}  // namespace

Overlay::Overlay() : capture_(std::make_unique<SceneCapture>()) {}
Overlay::~Overlay() { stop(); }

void Overlay::start(const std::wstring& fontPath) {
  if (thread_.joinable()) return;
  fontPath_ = fontPath;
  thread_ = std::thread([this] { run(); });
}

void Overlay::stop() {
  HWND h = hwnd_;
  if (h) PostMessageW(h, WM_CLOSE, 0, 0);
  if (thread_.joinable()) thread_.join();
}

void Overlay::prepare() {
  HWND h = hwnd_;
  if (h && !preparePosted_.exchange(true)) PostMessageW(h, kPrepare, 0, 0);
}

void Overlay::cancelPrepare() {
  HWND h = hwnd_;
  if (h) PostMessageW(h, kUnprepare, 0, 0);
}

void Overlay::startCapture(HWND g) {
  captureTried_ = true;  // once per opening
  capturing_ = capture_->start(d3d_.Get(), g);
}

void Overlay::stopCapture() {
  capture_->stop();
  capturing_ = false;
  scene_.Reset();
  captureTried_ = false;
}

void Overlay::setDrawingAllowed(bool allowed) {
  if (drawingAllowed_.exchange(allowed) != allowed) {
    logf(allowed ? "Overlay: drawing the wheel (borderless or windowed)"
                 : "Overlay: Adanos runs in exclusive fullscreen; the wheel needs Display mode Borderless to be visible. "
                   "Shortcuts still work.");
    HWND h = hwnd_;
    if (h) PostMessageW(h, kWake, 0, 0);
  }
}

HWND Overlay::gameWindow() const {
  HWND g = game_;
  if (g && IsWindow(g)) return g;
  FindCtx c{GetCurrentProcessId(), hwnd_, nullptr, 0};
  EnumWindows(findBiggest, reinterpret_cast<LPARAM>(&c));
  return c.best;
}

LRESULT CALLBACK Overlay::wndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;
    case WM_NCHITTEST:
      return HTTRANSPARENT;
    case WM_CLOSE:
      DestroyWindow(h);
      return 0;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(h, msg, wp, lp);
}

bool Overlay::initDevice() {
  const ULONGLONG t0 = GetTickCount64();
  HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr,
                                 0, D3D11_SDK_VERSION, &d3d_, nullptr, &ctx_);
  if (FAILED(hr))
    hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                           D3D11_SDK_VERSION, &d3d_, nullptr, &ctx_);
  ComPtr<IDXGIDevice> dxgi;
  if (FAILED(hr) || FAILED(d3d_.As(&dxgi)) || FAILED(renderer_.factory()->CreateDevice(dxgi.Get(), &d2dDevice_)) ||
      FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc_)) ||
      FAILED(DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&dcomp_))) ||
      FAILED(dcomp_->CreateTargetForHwnd(hwnd_, TRUE, &dcompTarget_)) || FAILED(dcomp_->CreateVisual(&visual_))) {
    if (!deviceFailLogged_)
      logf("Overlay: no Direct3D 11 / DirectComposition (0x%08lX); the wheel will not be drawn",
           static_cast<unsigned long>(hr));
    deviceFailLogged_ = true;
    releaseDevice();
    return false;
  }
  dc_->SetDpi(96.f, 96.f);
  dc_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  deviceAlive_ = true;
  if (const ULONGLONG ms = GetTickCount64() - t0; ms > 150)
    logf("Overlay: the graphics device took %llu ms to start", ms);
  return true;
}

void Overlay::releaseDevice() {
  stopCapture();
  renderer_.dropDeviceResources();
  if (dc_) dc_->SetTarget(nullptr);
  target_.Reset();
  if (frameReady_) CloseHandle(frameReady_);
  frameReady_ = nullptr;
  swap_.Reset();
  visual_.Reset();
  dcompTarget_.Reset();
  dcomp_.Reset();
  dc_.Reset();
  d2dDevice_.Reset();
  if (ctx_) {
    ctx_->ClearState();
    ctx_->Flush();
  }
  ctx_.Reset();
  d3d_.Reset();
  w_ = h_ = 0;
  deviceAlive_ = false;
}

bool Overlay::ensureSize(int w, int h) {
  if (swap_ && w == w_ && h == h_) return true;
  dc_->SetTarget(nullptr);
  target_.Reset();
  if (!swap_) {
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(d3d_.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) || FAILED(adapter->GetParent(IID_PPV_ARGS(&factory))))
      return false;
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = static_cast<UINT>(w);
    sd.Height = static_cast<UINT>(h);
    sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.Scaling = DXGI_SCALING_STRETCH;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    sd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    // One frame in flight at most: each frame shows the stick as it is now, not three frames ago.
    sd.Flags = kSwapFlags;
    if (FAILED(factory->CreateSwapChainForComposition(d3d_.Get(), &sd, nullptr, &swap_))) return false;
    ComPtr<IDXGISwapChain2> sc2;
    if (SUCCEEDED(swap_.As(&sc2)) && SUCCEEDED(sc2->SetMaximumFrameLatency(1)))
      frameReady_ = sc2->GetFrameLatencyWaitableObject();
    visual_->SetContent(swap_.Get());
    dcompTarget_->SetRoot(visual_.Get());
    dcomp_->Commit();
  } else if (FAILED(swap_->ResizeBuffers(2, static_cast<UINT>(w), static_cast<UINT>(h), DXGI_FORMAT_B8G8R8A8_UNORM,
                                         kSwapFlags))) {
    return false;
  }
  ComPtr<IDXGISurface> surface;
  if (FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(&surface))) ||
      FAILED(dc_->CreateBitmapFromDxgiSurface(
          surface.Get(),
          D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                  D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)),
          &target_)))
    return false;
  dc_->SetTarget(target_.Get());
  w_ = w;
  h_ = h;
  return true;
}

void Overlay::hide() {
  if (shown_) {
    ShowWindow(hwnd_, SW_HIDE);
    shown_ = false;
  }
  stopCapture();
}

bool Overlay::frame() {
  // Wait until the display takes a new frame, then read the model: the newest input goes on screen.
  if (frameReady_) WaitForSingleObjectEx(frameReady_, 100, TRUE);
  OverlayModel m;
  {
    std::lock_guard lock(mx_);
    m = model_;
  }
  const unsigned long long now = GetTickCount64();
  HWND g = drawingAllowed_ ? gameWindow() : nullptr;
  if (!g || IsIconic(g) || (!dc_ && !initDevice())) {
    hide();
    return false;
  }
  RECT cr;
  GetClientRect(g, &cr);
  POINT tl{0, 0};
  ClientToScreen(g, &tl);
  const int w = cr.right, h = cr.bottom;
  if (w < 64 || h < 64 || !ensureSize(w, h)) {
    hide();
    return false;
  }

  // The game's picture behind the wheel: captured while the wheel is up, cropped to the client area.
  if (m.visible && liveBlur_ && captureSupported_ && !capture_->running() && !captureTried_) startCapture(g);
  if (capture_->running()) {
    RECT frameRect{};
    if (FAILED(DwmGetWindowAttribute(g, DWMWA_EXTENDED_FRAME_BOUNDS, &frameRect, sizeof frameRect)))
      GetWindowRect(g, &frameRect);
    const RECT crop{tl.x - frameRect.left, tl.y - frameRect.top, tl.x - frameRect.left + w, tl.y - frameRect.top + h};
    bool recreated = false;
    if (capture_->update(ctx_.Get(), crop, recreated) && (recreated || !scene_)) {
      ComPtr<IDXGISurface> surface;
      scene_.Reset();
      if (SUCCEEDED(capture_->texture()->QueryInterface(IID_PPV_ARGS(&surface))))
        dc_->CreateBitmapFromDxgiSurface(
            surface.Get(),
            D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                    D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)),
            &scene_);
    }
  }

  dc_->BeginDraw();
  const bool keep = renderer_.drawFrame(dc_.Get(), m, static_cast<float>(w), static_cast<float>(h), scene_.Get(), now);
  const HRESULT hr = dc_->EndDraw();
  if (hr == D2DERR_RECREATE_TARGET) {
    logf("Overlay: graphics device lost, recreating it");
    hide();
    releaseDevice();
    return true;  // the next frame builds a new one
  }
  swap_->Present(1, 0);  // paces this loop to the display

  if (!keep) {
    hide();
    return false;
  }
  const RECT want{tl.x, tl.y, tl.x + w, tl.y + h};
  if (!shown_ || !EqualRect(&want, &placed_)) {
    SetWindowPos(hwnd_, HWND_TOPMOST, want.left, want.top, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    placed_ = want;
    shown_ = true;
  }
  return true;
}

void Overlay::run() {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);  // window capture's API waits on results: not an STA
  if (!renderer_.init(fontPath_)) {
    logf("Overlay: Direct2D unavailable; the wheel will not be drawn");
    CoUninitialize();
    return;
  }
  HINSTANCE inst = nullptr;  // this module (the layer DLL inside Adanos, or the test exe)
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCWSTR>(&Overlay::wndProc), &inst);
  WNDCLASSEXW wc{sizeof wc};
  wc.lpfnWndProc = wndProc;
  wc.hInstance = inst;
  wc.lpszClassName = kClass;
  RegisterClassExW(&wc);
  // Layered + transparent: clicks pass through to the game; no redirection bitmap: DirectComposition draws it.
  HWND h = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST |
                               WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                           kClass, L"G3Pad wheel", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, inst, nullptr);
  if (!h) {
    logf("Overlay: cannot create the window (%lu)", GetLastError());
    CoUninitialize();
    return;
  }
  SetLayeredWindowAttributes(h, 0, 255, LWA_ALPHA);
  hwnd_ = h;
  if (initDevice()) {  // once at the start, so that the log says what the wheel can do
    std::string why;
    captureSupported_ = SceneCapture::supported(why);
    logf(captureSupported_ ? "Overlay: GPU drawing, live blur of the game behind the wheel"
                           : "Overlay: GPU drawing; no live blur (%s), the wheel dims the game instead",
         why.c_str());
    SetTimer(h, kIdleTimer, kIdleReleaseMs, nullptr);
  }

  bool active = false;
  auto handle = [&](const MSG& msg) {  // our own messages; everything is also dispatched
    if (msg.message == kPrepare) {
      preparePosted_ = false;
      if (!dc_) initDevice();
      if (!active) {
        SetTimer(h, kIdleTimer, kIdleReleaseMs, nullptr);  // (re)start the countdown
        // Capture the game now: by the time the wheel opens, its first frame has the blurred game.
        HWND g = drawingAllowed_ ? gameWindow() : nullptr;
        if (dc_ && g && !IsIconic(g) && liveBlur_ && captureSupported_ && !capture_->running()) startCapture(g);
      }
    } else if (msg.message == kUnprepare) {
      if (!active) stopCapture();
    } else if (msg.message == WM_TIMER && msg.wParam == kIdleTimer) {
      KillTimer(h, kIdleTimer);
      if (!active) releaseDevice();
    } else if (msg.message == kWake && !active) {
      std::lock_guard lock(mx_);
      active = model_.visible;
    }
  };
  for (;;) {
    MSG msg;
    if (active) {
      while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) goto done;
        handle(msg);
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }
      active = frame();
      if (!active) SetTimer(h, kIdleTimer, kIdleReleaseMs, nullptr);  // the wheel is gone: release soon
    } else {
      const BOOL r = GetMessageW(&msg, nullptr, 0, 0);
      if (r <= 0) break;
      handle(msg);
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
done:
  hwnd_ = nullptr;
  releaseDevice();
  CoUninitialize();
}

}  // namespace g3pad
