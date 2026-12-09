#pragma once
#include <windows.h>
#include <d3d11.h>

#include <memory>
#include <string>

namespace g3pad {

// The game window's picture, live, through Windows.Graphics.Capture (the API screen recorders use),
// without Windows' yellow capture border. Each new frame is copied (cropped to the game's client
// area) into a texture of our own, which the overlay blurs behind the wheel.
// Use from one thread, which must not be a single-threaded COM apartment.
class SceneCapture {
 public:
  SceneCapture();
  ~SceneCapture();
  // Whether borderless window capture is available here; asks Windows for it once.
  static bool supported(std::string& why);

  bool start(ID3D11Device* device, HWND window);
  void stop();
  bool running() const;
  // Takes the newest frame, if one arrived, cropping it to `crop` (in the captured picture's pixels).
  // Returns true when texture() holds a frame. `recreated` is set when texture() is a new object.
  bool update(ID3D11DeviceContext* ctx, const RECT& crop, bool& recreated);
  ID3D11Texture2D* texture() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> p_;
};

}  // namespace g3pad
