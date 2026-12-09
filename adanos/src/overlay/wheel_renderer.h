#pragma once
#include <d2d1_1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "overlay/model.h"

namespace g3pad {

// Draws the quick-slot wheel with Direct2D. The look is Gothic 3's, as Adanos renders it: the wheel is
// built like the HUD's compass (brass rim, spokes and inner ring around teal glass panes, the compass
// needle's fleur-de-lis as the pointer), in Adanos's interface font at Gothic 3's GUI sizes, with the
// game's item icons and the quick-slot bar's capsule. The staging is that of current radial menus: the
// running game blurred and darkened behind it, a selection that lights up, a pointer that follows the
// stick, staggered entry, a confirming pulse on use and a quick fade on close. Without the game's
// pictures it falls back to plainer glass sectors. Used by the overlay window and by tests.
class WheelRenderer {
 public:
  bool init(const std::wstring& fontPath);  // fontPath: Gothic3.ttf (used only if Adanos's font is "Gothic3")
  ID2D1Factory1* factory() const { return d2d_.Get(); }

  // Size of the wheel's box in a game window of gameW x gameH.
  static void boxFor(int gameW, int gameH, float size, int& w, int& h);

  // One frame over the whole game window: the backdrop (scene = the game's latest frame, blurred;
  // null until one arrives) and the wheel centred. Returns false once the wheel has faded out after
  // closing: the overlay can then hide. Text is drawn for a transparent target (grayscale).
  bool drawFrame(ID2D1DeviceContext* dc, const OverlayModel& m, float gameW, float gameH, ID2D1Bitmap* scene,
                 unsigned long long nowTick);
  void dropDeviceResources();  // call when the device context or its device is released

  // Test helpers. renderToPng draws one frame over `scene` (stretched to the window): settled when
  // atMs < 0, else atMs milliseconds after the wheel opened. timeFrames draws the opening on the GPU
  // and returns milliseconds per frame, GPU work included (-1 without a GPU).
  bool renderToPng(const OverlayModel& m, int gameW, int gameH, const std::shared_ptr<const Image>& scene,
                   const std::wstring& path, float atMs = -1.f);
  double timeFrames(const OverlayModel& m, int gameW, int gameH, const std::shared_ptr<const Image>& scene,
                    int frames);

 private:
  void drawWheel(ID2D1DeviceContext* dc, const OverlayModel& m, float w, float h, unsigned long long now, float gameH,
                 float presence);
  void drawBackdrop(ID2D1DeviceContext* dc, float W, float H, ID2D1Bitmap* scene, unsigned long long now,
                    float presence, D2D1_POINT_2F wheelCentre, float R);
  // The wheel as the HUD's compass (m.art.hud()): see the definition.
  void drawCompass(ID2D1DeviceContext* rt, const OverlayModel& m, float w, float h, unsigned long long now,
                   D2D1_POINT_2F c, float R, float selP, float selSpring, float pulse, ID2D1BitmapBrush* marble);
  // The compass's metal, lit from the upper left: a ring between radii r0 and r1 (kind 0 the rim, 1 the
  // inner ring), and a spoke from radius a to b at deg degrees, hw wide on either side. key names the
  // ring or spoke for the cache.
  void brassRing(ID2D1RenderTarget* rt, D2D1_POINT_2F c, float r0, float r1, int kind, int key);
  void brassSpoke(ID2D1RenderTarget* rt, D2D1_POINT_2F c, float a, float b, float deg, float hw, int key);
  // Gradient stops of the compass's metal: for a ring's band at f (0 inner edge .. 1 outer edge), along
  // the light's direction; for a spoke (kind 2), across it, its clockwise side facing the light by d.
  ID2D1GradientStopCollection* brassStops(ID2D1RenderTarget* rt, int key, int kind, float f, float d);
  // Reads the compass picture's metal into metal_: its rim and inner ring by position across them and by
  // how much they face the light, and the cross-section of its spokes.
  void readMetal(const Image& compass);
  // The quick-slot bar's gold capsule stretched to r: its ornamented ends kept, its middle widened.
  void barCapsule(ID2D1RenderTarget* rt, const OverlayModel& m, const D2D1_RECT_F& r, float opacity);
  void useTarget(ID2D1RenderTarget* rt);  // device resources are per render target
  void useFont(const std::wstring& face);
  Microsoft::WRL::ComPtr<IDWriteTextFormat> format(float size, bool bold, bool center, bool wrap);
  void text(ID2D1RenderTarget* rt, const std::wstring& s, const D2D1_RECT_F& box, float size, bool bold,
            D2D1_COLOR_F color, bool wrap = true, bool shadow = false);
  // One line of upper-case, letter-spaced text centred on c.
  void caps(ID2D1RenderTarget* rt, const std::wstring& s, D2D1_POINT_2F c, float size, D2D1_COLOR_F color);
  float textWidth(const std::wstring& s, float size, bool bold);
  // A stack count, its right edge at corner.x and its middle at corner.y, over a dark shadow.
  void count(ID2D1RenderTarget* rt, int n, D2D1_POINT_2F corner, float size, D2D1_COLOR_F color);
  // Centred text wrapped at word boundaries into at most maxLines lines within maxW x maxH, shrinking
  // the font from size towards minSize until it fits. height receives the text's height.
  Microsoft::WRL::ComPtr<IDWriteTextLayout> fitLayout(const std::wstring& s, float maxW, float maxH, float size,
                                                      float minSize, int maxLines, bool bold, float& height);
  void glyph(ID2D1RenderTarget* rt, int button, PadStyle style, D2D1_POINT_2F c, float d, float alpha, bool lit);
  Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap(ID2D1RenderTarget* rt, const std::shared_ptr<const Image>& img);
  void drawIcon(ID2D1RenderTarget* rt, const std::shared_ptr<const Image>& img, D2D1_POINT_2F c, float size,
                float opacity);
  void glow(ID2D1RenderTarget* rt, D2D1_POINT_2F c, float radius, D2D1_COLOR_F color);
  Microsoft::WRL::ComPtr<ID2D1PathGeometry> sector(D2D1_POINT_2F c, float rIn, float rOut, float mid, float half,
                                                   float gap, bool outerOnly = false);

  Microsoft::WRL::ComPtr<ID2D1Factory1> d2d_;
  Microsoft::WRL::ComPtr<IDWriteFactory> dw_;
  Microsoft::WRL::ComPtr<ID2D1StrokeStyle> round_;
  Microsoft::WRL::ComPtr<IDWriteFontCollection> gothicFonts_;  // Gothic3.ttf, if loaded
  std::wstring gothicFamily_;
  std::wstring face_ = L"Times New Roman";
  IDWriteFontCollection* coll_ = nullptr;  // null: system fonts
  float lineK_ = 1.15f, baseK_ = 0.90f;   // line height and baseline per font size (Times New Roman)
  float u_ = 1.0f;                         // one Gothic 3 GUI pixel in this window

  // Presence and animation.
  bool animate_ = true;
  bool opened_ = false, closing_ = false;
  OverlayModel shown_;  // what is on screen; kept while the wheel fades out
  unsigned long long openT_ = 0, closeT_ = 0, selT_ = 0, sceneT_ = 0, lastT_ = 0;
  bool hadScene_ = false;
  int sel_ = -1, prevSel_ = -1;
  float needle_ = 0, needleA_ = 0;  // needle angle (degrees) and opacity

  // Device resources.
  ID2D1RenderTarget* cachedRt_ = nullptr;
  struct CachedBitmap {
    std::shared_ptr<const Image> img;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> bmp;
  };
  std::unordered_map<const Image*, CachedBitmap> bitmaps_;
  ID2D1DeviceContext* effectsDc_ = nullptr;
  Microsoft::WRL::ComPtr<ID2D1Effect> blur_, grade_;
  std::unordered_map<int, Microsoft::WRL::ComPtr<ID2D1GradientStopCollection>> stops_;  // the metal's shading
  static constexpr int kMetalF = 7, kMetalD = 9;  // positions across a ring, directions to the light
  struct Metal {
    D2D1_COLOR_F ring[2][kMetalF][kMetalD];  // [rim, inner ring][inner edge .. outer edge][away .. towards the light]
    D2D1_COLOR_F spoke[kMetalD];             // across a spoke, counter-clockwise side first
  } metal_{};
  const Image* metalFor_ = nullptr;  // the compass picture metal_ was read from
  float confirm_ = -1.f;  // 0..1 while a used slot's pulse plays out, else -1
};

}  // namespace g3pad
