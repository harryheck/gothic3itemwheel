#pragma once
#include <windows.h>
#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "overlay/model.h"
#include "overlay/scene_capture.h"
#include "overlay/wheel_renderer.h"

namespace g3pad {

// A click-through, never-activated window over the game's client area, on its own thread. It draws
// with Direct2D on the GPU into a DirectComposition swap chain (per-pixel alpha), at the display's
// rate while the wheel is shown and not at all otherwise. Behind the wheel it blurs the game's own
// picture, captured live; without capture it only dims.
//
// The graphics device exists only around a use of the wheel: prepare() builds it while the wheel
// button is held, and it is released a few seconds after the wheel closes. Adanos draws with
// Direct3D 12, so between uses no Direct3D 11 driver state of ours is left in the game, and none at
// all when Adanos quits (it exits without SDL_Quit, so nothing of ours is torn down then).
class Overlay {
 public:
  Overlay();
  ~Overlay();
  void start(const std::wstring& fontPath);
  void stop();
  void setGameWindow(HWND h) { game_ = h; }
  void setDrawingAllowed(bool allowed);  // false in exclusive fullscreen
  void setLiveBlur(bool on) { liveBlur_ = on; }
  // The wheel may open soon: have the graphics device and the picture of the game behind the wheel
  // ready, so the first frame is already the finished look. Cheap to call often.
  void prepare();
  void cancelPrepare();  // it did not open (a tap): stop capturing the game
  bool deviceAlive() const { return deviceAlive_; }
  bool capturing() const { return capturing_; }
  static constexpr unsigned kIdleReleaseMs = 5000;

  template <typename F>
  void update(F&& change) {
    {
      std::lock_guard lock(mx_);
      change(model_);
    }
    HWND h = hwnd_;
    if (h) PostMessageW(h, WM_APP + 1, 0, 0);
  }

 private:
  static LRESULT CALLBACK wndProc(HWND, UINT, WPARAM, LPARAM);
  void run();
  bool initDevice();
  void releaseDevice();
  bool ensureSize(int w, int h);
  bool frame();  // false: nothing to show, the loop can sleep
  void hide();
  void startCapture(HWND game);
  void stopCapture();
  HWND gameWindow() const;

  std::thread thread_;
  std::wstring fontPath_;
  std::atomic<HWND> hwnd_{nullptr};
  std::atomic<HWND> game_{nullptr};
  std::atomic<bool> drawingAllowed_{true};
  std::atomic<bool> liveBlur_{true};
  std::atomic<bool> deviceAlive_{false};
  std::atomic<bool> preparePosted_{false};
  std::atomic<bool> capturing_{false};
  bool deviceFailLogged_ = false;
  std::mutex mx_;
  OverlayModel model_;
  WheelRenderer renderer_;

  // Device resources (overlay thread only).
  Microsoft::WRL::ComPtr<ID3D11Device> d3d_;
  Microsoft::WRL::ComPtr<ID3D11DeviceContext> ctx_;
  Microsoft::WRL::ComPtr<ID2D1Device> d2dDevice_;
  Microsoft::WRL::ComPtr<ID2D1DeviceContext> dc_;
  Microsoft::WRL::ComPtr<IDXGISwapChain1> swap_;
  HANDLE frameReady_ = nullptr;  // signalled when the swap chain takes a new frame (latency 1)
  Microsoft::WRL::ComPtr<ID2D1Bitmap1> target_;
  Microsoft::WRL::ComPtr<IDCompositionDevice> dcomp_;
  Microsoft::WRL::ComPtr<IDCompositionTarget> dcompTarget_;
  Microsoft::WRL::ComPtr<IDCompositionVisual> visual_;
  Microsoft::WRL::ComPtr<ID2D1Bitmap1> scene_;
  std::unique_ptr<SceneCapture> capture_;
  bool captureSupported_ = false;
  bool captureTried_ = false;
  int w_ = 0, h_ = 0;
  RECT placed_{};
  bool shown_ = false;
};

}  // namespace g3pad
