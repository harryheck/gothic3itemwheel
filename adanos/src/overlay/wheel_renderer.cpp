#include "overlay/wheel_renderer.h"

#include <windows.h>
#include <d2d1effects.h>
#include <d3d11.h>
#include <dwrite_3.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>

#include "common/log.h"
#include "common/paths.h"

using Microsoft::WRL::ComPtr;

namespace g3pad {
namespace {

constexpr float kPi = 3.14159265358979323846f;

D2D1_COLOR_F col(int r, int g, int b, float a = 1.0f) { return D2D1::ColorF(r / 255.f, g / 255.f, b / 255.f, a); }
D2D1_COLOR_F alpha(D2D1_COLOR_F c, float a) {
  c.a *= a;
  return c;
}
D2D1_COLOR_F mix(D2D1_COLOR_F a, D2D1_COLOR_F b, float t) {
  return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

// Gothic 3's HUD palette (theme_g3.thm and the HUD atlases in gui.pak), used sparingly.
const D2D1_COLOR_F kText = col(233, 217, 199);     // theme text
const D2D1_COLOR_F kTextHi = col(255, 241, 226);   // theme text, highlighted
const D2D1_COLOR_F kTextDim = col(180, 160, 138);  // theme text, disabled
const D2D1_COLOR_F kGold = col(206, 182, 140);     // quick-slot numbers
const D2D1_COLOR_F kGoldHi = col(238, 208, 150);   // lit gold
const D2D1_COLOR_F kLine = col(190, 160, 105);     // frame gold
const D2D1_COLOR_F kTeal = col(18, 42, 42, 0.96f); // the marble's mean colour, when the picture is missing

// Gothic 3 GUI font heights (g3.gui.res, at 768 lines).
constexpr float kName = 22.f, kBody = 19.f, kLabel = 16.f, kSmall = 14.f, kCaps = 14.f, kMin = 12.f;

// Motion, in milliseconds. Short and front-loaded (ease-out): the wheel is readable on its first frame
// and settled within a tenth of a second or so; nothing makes the player wait.
constexpr float kOpenMs = 110.f;      // fade and grow in
constexpr float kStaggerMs = 4.f;     // per slot, clockwise from slot 1
constexpr float kSectorMs = 100.f;    // each sector's slide in
constexpr float kRowDelayMs = 25.f, kRowMs = 110.f;  // the shortcut row under the wheel
constexpr float kSelectMs = 75.f;     // the highlight moving to a new slot
constexpr float kSpringMs = 160.f;    // the chosen icon's spring
constexpr float kNeedleMs = 18.f;     // the needle following the stick (time constant)
constexpr float kCloseMs = 90.f, kCloseUsedMs = 170.f;  // fade out; a use shows its pulse first
constexpr float kSceneMs = 110.f;     // the blurred game, when its first picture arrives late

D2D1_POINT_2F polar(D2D1_POINT_2F c, float r, float deg) {
  const float a = deg * kPi / 180.f;
  return D2D1::Point2F(c.x + r * std::sin(a), c.y - r * std::cos(a));
}

float easeOut(float t) {
  t = std::clamp(t, 0.f, 1.f);
  const float k = 1.f - t;
  return 1.f - k * k * k;
}

float easeOutBack(float t) {  // overshoots a little, then settles: a spring's feel
  t = std::clamp(t, 0.f, 1.f);
  const float s = 1.6f, k = t - 1.f;
  return 1.f + (s + 1.f) * k * k * k + s * k * k;
}

float since(unsigned long long now, unsigned long long t) { return now >= t ? static_cast<float>(now - t) : 0.f; }

float angleDelta(float from, float to) { return std::fmod(to - from + 540.f, 360.f) - 180.f; }

std::wstring upper(const std::wstring& s) {
  std::wstring o(s);
  if (!s.empty())
    LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, s.c_str(), static_cast<int>(s.size()), o.data(),
                  static_cast<int>(o.size()), nullptr, nullptr, 0);
  return o;
}

const wchar_t* tr(UiLang l, const wchar_t* en, const wchar_t* german, const wchar_t* polish) {
  return l == UiLang::German ? german : l == UiLang::Polish ? polish : en;
}

// Buttons shown as a pill with a short label rather than a round face button.
bool pillButton(int b) {
  return b == LeftShoulder || b == RightShoulder || b == Back || b == Start || b == Guide || b == LeftStick ||
         b == RightStick || b == Touchpad || (b >= Misc1 && b <= LeftPaddle2) || (b >= Misc2 && b <= Misc6);
}
float glyphWidth(int b, float d) { return pillButton(b) ? d * 1.64f : d; }

// The shortcut row's entries as drawn, from the model's bar.
struct RowItem {
  int button;
  std::wstring label;
  std::shared_ptr<const Image> icon;
  bool bound, lit;
  int amount;  // shown at the icon when 0 or more
};
std::vector<RowItem> rowItems(const OverlayModel& m, unsigned long long now) {
  std::vector<RowItem> v;
  for (const RowEntry& e : m.bar) {
    if (e.button < 0) continue;
    const bool lit = m.flash == e.code && now - m.flashTick < 700;
    if (e.code >= 0 && e.code < 10) {  // a quick slot, used directly
      const size_t i = static_cast<size_t>(e.code);
      const bool filled = m.slotIcons[i] || !m.slotNames[i].empty();
      std::wstring name = m.slotNames[i];
      if (name.empty()) name = std::wstring(tr(m.lang, L"Slot ", L"Platz ", L"Slot ")) + std::to_wstring(e.code + 1);
      v.push_back({e.button, name, m.slotIcons[i], m.slotBound[i] && filled, lit, m.slotAmounts[i] > 1 ? m.slotAmounts[i] : -1});
    } else if (e.code >= 10 && e.code < 13) {
      const int k = e.code - 10;
      v.push_back({e.button, m.potionNames[k], m.potionIcons[k], m.potionBound[k], lit, m.potionAmounts[k]});
    } else if (e.code == kCodeClose) {
      v.push_back({e.button, tr(m.lang, L"Close", L"Schließen", L"Zamknij"), nullptr, true, false, -1});
    }
  }
  return v;
}

}  // namespace

bool WheelRenderer::init(const std::wstring& fontPath) {
  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, d2d_.GetAddressOf()))) return false;
  if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                 reinterpret_cast<IUnknown**>(dw_.GetAddressOf()))))
    return false;
  d2d_->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                      D2D1_LINE_JOIN_ROUND),
                          nullptr, 0, &round_);
  ComPtr<IDWriteFactory5> dw5;
  if (!fontPath.empty() && fileExists(fontPath) && SUCCEEDED(dw_.As(&dw5))) {
    ComPtr<IDWriteFontSetBuilder1> builder;
    ComPtr<IDWriteFontFile> file;
    ComPtr<IDWriteFontSet> set;
    ComPtr<IDWriteFontCollection1> coll;
    if (SUCCEEDED(dw5->CreateFontSetBuilder(&builder)) &&
        SUCCEEDED(dw5->CreateFontFileReference(fontPath.c_str(), nullptr, &file)) &&
        SUCCEEDED(builder->AddFontFile(file.Get())) && SUCCEEDED(builder->CreateFontSet(&set)) &&
        SUCCEEDED(dw5->CreateFontCollectionFromFontSet(set.Get(), &coll)) && coll->GetFontFamilyCount() > 0) {
      ComPtr<IDWriteFontFamily> fam;
      ComPtr<IDWriteLocalizedStrings> names;
      wchar_t name[128] = {};
      if (SUCCEEDED(coll->GetFontFamily(0, &fam)) && SUCCEEDED(fam->GetFamilyNames(&names)) &&
          SUCCEEDED(names->GetString(0, name, 128))) {
        gothicFamily_ = name;
        gothicFonts_ = coll;
      }
    }
  }
  return true;
}

void WheelRenderer::useFont(const std::wstring& face) {
  face_ = face.empty() ? std::wstring(L"Times New Roman") : face;
  if (gothicFonts_ && _wcsicmp(face_.c_str(), gothicFamily_.c_str()) == 0) {
    coll_ = gothicFonts_.Get();
    lineK_ = 1.40f;  // Gothic3.ttf: typo ascender 1.07 em, descender 0.38 em
    baseK_ = 1.07f;
  } else {
    coll_ = nullptr;
    lineK_ = 1.15f;  // Times New Roman: ascent 0.89 em, descent 0.22 em
    baseK_ = 0.90f;
  }
}

void WheelRenderer::boxFor(int gameW, int gameH, float size, int& w, int& h) {
  float R = 0.33f * static_cast<float>(gameH) * std::clamp(size, 0.6f, 1.3f);
  w = std::min(gameW, static_cast<int>(R * 3.5f));
  h = std::min(gameH, static_cast<int>(R * 3.0f));
}

void WheelRenderer::dropDeviceResources() {
  bitmaps_.clear();
  stops_.clear();
  cachedRt_ = nullptr;
  blur_.Reset();
  grade_.Reset();
  effectsDc_ = nullptr;
}

void WheelRenderer::useTarget(ID2D1RenderTarget* rt) {
  if (rt == cachedRt_) return;
  bitmaps_.clear();
  stops_.clear();
  cachedRt_ = rt;
}

ComPtr<ID2D1Bitmap> WheelRenderer::bitmap(ID2D1RenderTarget* rt, const std::shared_ptr<const Image>& img) {
  if (!img || img->w <= 0 || img->h <= 0) return nullptr;
  useTarget(rt);
  if (auto it = bitmaps_.find(img.get()); it != bitmaps_.end()) return it->second.bmp;
  if (bitmaps_.size() > 96) bitmaps_.clear();
  ComPtr<ID2D1Bitmap> bmp;
  const auto props =
      D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
  if (FAILED(rt->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(img->w), static_cast<UINT32>(img->h)), img->px.data(),
                              static_cast<UINT32>(img->w) * 4, props, &bmp)))
    return nullptr;
  bitmaps_[img.get()] = {img, bmp};
  return bmp;
}

ComPtr<IDWriteTextFormat> WheelRenderer::format(float size, bool bold, bool center, bool wrap) {
  ComPtr<IDWriteTextFormat> f;
  dw_->CreateTextFormat(face_.c_str(), coll_, bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &f);
  if (!f) return f;
  f->SetTextAlignment(center ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING);
  f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  f->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
  DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
  ComPtr<IDWriteInlineObject> ellipsis;
  dw_->CreateEllipsisTrimmingSign(f.Get(), &ellipsis);
  f->SetTrimming(&trim, ellipsis.Get());
  return f;
}

void WheelRenderer::text(ID2D1RenderTarget* rt, const std::wstring& s, const D2D1_RECT_F& box, float size,
                         bool bold, D2D1_COLOR_F color, bool wrap, bool shadow) {
  if (s.empty() || color.a <= 0.f) return;
  auto f = format(size, bold, true, wrap);
  ComPtr<ID2D1SolidColorBrush> b, sb;
  rt->CreateSolidColorBrush(color, &b);
  if (!f || !b) return;
  if (shadow) {  // a soft dark copy keeps HUD text legible over bright scenes
    rt->CreateSolidColorBrush(col(0, 0, 0, 0.8f * color.a), &sb);
    const float o = std::max(1.0f, 1.2f * u_);
    D2D1_RECT_F sh{box.left + o, box.top + o, box.right + o, box.bottom + o};
    if (sb) rt->DrawText(s.c_str(), static_cast<UINT32>(s.size()), f.Get(), sh, sb.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
  }
  rt->DrawText(s.c_str(), static_cast<UINT32>(s.size()), f.Get(), box, b.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void WheelRenderer::count(ID2D1RenderTarget* rt, int n, D2D1_POINT_2F corner, float size, D2D1_COLOR_F color) {
  const std::wstring s = std::to_wstring(n);
  const float tw = textWidth(s, size, true);
  text(rt, s, {corner.x - tw - 3.f, corner.y - size, corner.x + 3.f, corner.y + size}, size, true, color, false, true);
}

void WheelRenderer::caps(ID2D1RenderTarget* rt, const std::wstring& s, D2D1_POINT_2F c, float size,
                         D2D1_COLOR_F color) {
  if (s.empty() || color.a <= 0.f) return;
  const std::wstring t = upper(s);
  auto f = format(size, false, true, false);
  ComPtr<IDWriteTextLayout> l;
  const float boxW = 4000.f, boxH = size * 2.f;
  if (!f || FAILED(dw_->CreateTextLayout(t.c_str(), static_cast<UINT32>(t.size()), f.Get(), boxW, boxH, &l))) return;
  ComPtr<IDWriteTextLayout1> l1;
  if (SUCCEEDED(l.As(&l1))) {
    const float track = size * 0.16f;  // letter-spaced capitals
    l1->SetCharacterSpacing(track / 2, track / 2, 0, {0, static_cast<UINT32>(t.size())});
  }
  ComPtr<ID2D1SolidColorBrush> b, sb;
  rt->CreateSolidColorBrush(color, &b);
  rt->CreateSolidColorBrush(col(0, 0, 0, 0.75f * color.a), &sb);
  const float o = std::max(1.0f, u_);
  if (sb) rt->DrawTextLayout({c.x - boxW / 2 + o, c.y - boxH / 2 + o}, l.Get(), sb.Get());
  if (b) rt->DrawTextLayout({c.x - boxW / 2, c.y - boxH / 2}, l.Get(), b.Get());
}

ComPtr<IDWriteTextLayout> WheelRenderer::fitLayout(const std::wstring& s, float maxW, float maxH, float size,
                                                   float minSize, int maxLines, bool bold, float& height) {
  ComPtr<IDWriteTextLayout> last;
  height = 0;
  for (float fs = size;; fs = std::max(minSize, fs * 0.93f)) {
    ComPtr<IDWriteTextFormat> f;
    dw_->CreateTextFormat(face_.c_str(), coll_, bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                          DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, fs, L"en-us", &f);
    if (!f) return last;
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_WHOLE_WORD);
    f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, fs * lineK_, fs * baseK_);
    ComPtr<IDWriteTextLayout> l;
    if (FAILED(dw_->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()), f.Get(), maxW, maxH, &l))) return last;
    DWRITE_TEXT_METRICS m{};
    l->GetMetrics(&m);
    last = l;
    height = m.height;
    if (m.lineCount <= static_cast<UINT32>(maxLines) && m.left >= -0.5f && m.width <= maxW + 0.5f &&
        m.height <= maxH + 0.5f)
      return l;
    if (fs <= minSize) {  // still too long at the smallest size: break inside words, end with an ellipsis
      const float h = std::min(maxH, fs * lineK_ * static_cast<float>(maxLines));
      f->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
      DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
      ComPtr<IDWriteInlineObject> ellipsis;
      dw_->CreateEllipsisTrimmingSign(f.Get(), &ellipsis);
      f->SetTrimming(&trim, ellipsis.Get());
      ComPtr<IDWriteTextLayout> t;
      if (SUCCEEDED(dw_->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()), f.Get(), maxW, h, &t))) {
        t->GetMetrics(&m);
        height = std::min(m.height, h);
        return t;
      }
      return last;
    }
  }
}

float WheelRenderer::textWidth(const std::wstring& s, float size, bool bold) {
  auto f = format(size, bold, false, false);
  ComPtr<IDWriteTextLayout> layout;
  if (!f || FAILED(dw_->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()), f.Get(), 10000.f, 1000.f, &layout)))
    return 0;
  DWRITE_TEXT_METRICS m{};
  layout->GetMetrics(&m);
  return m.widthIncludingTrailingWhitespace;
}

void WheelRenderer::glow(ID2D1RenderTarget* rt, D2D1_POINT_2F c, float radius, D2D1_COLOR_F color) {
  if (color.a <= 0.01f || radius <= 0) return;
  D2D1_GRADIENT_STOP stops[] = {{0.f, color}, {0.45f, alpha(color, 0.55f)}, {1.f, alpha(color, 0.f)}};
  ComPtr<ID2D1GradientStopCollection> sc;
  ComPtr<ID2D1RadialGradientBrush> b;
  rt->CreateGradientStopCollection(stops, 3, &sc);
  if (sc) rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(c, {0, 0}, radius, radius), sc.Get(), &b);
  if (b) rt->FillEllipse(D2D1::Ellipse(c, radius, radius), b.Get());
}

// Modern controller glyphs: a dark disc with a ring and symbol in the button's own (muted) colour.
void WheelRenderer::glyph(ID2D1RenderTarget* rt, int button, PadStyle style, D2D1_POINT_2F c, float d, float a,
                          bool lit) {
  const float r = d / 2, lw = std::max(1.f, d * 0.065f);
  D2D1_COLOR_F ink = kText;
  if (button >= South && button <= North && style != PadStyle::Nintendo) {
    static const D2D1_COLOR_F xbox[4] = {col(132, 192, 104), col(220, 104, 88), col(104, 156, 220), col(230, 192, 92)};
    static const D2D1_COLOR_F ps[4] = {col(132, 166, 230), col(226, 110, 110), col(212, 146, 200), col(104, 200, 172)};
    ink = (style == PadStyle::PlayStation ? ps : xbox)[button];
  }
  if (lit) glow(rt, c, d * 0.95f, alpha(ink, 0.45f * a));
  ComPtr<ID2D1SolidColorBrush> bf, bi, br;
  rt->CreateSolidColorBrush(col(14, 12, 10, 0.9f * a), &bf);
  rt->CreateSolidColorBrush(alpha(ink, a), &bi);
  rt->CreateSolidColorBrush(alpha(ink, (lit ? 1.f : 0.7f) * a), &br);
  if (!bf || !bi || !br) return;
  auto label = [&](const wchar_t* s, float size) {
    ComPtr<IDWriteTextFormat> fs;
    dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                          DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &fs);
    if (!fs) return;
    fs->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    fs->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    D2D1_RECT_F box{c.x - d * 1.2f, c.y - r - lw * 0.4f, c.x + d * 1.2f, c.y + r - lw * 0.4f};
    rt->DrawText(s, static_cast<UINT32>(wcslen(s)), fs.Get(), box, bi.Get());
  };

  if (pillButton(button)) {
    const bool ps = style == PadStyle::PlayStation;
    std::wstring s;
    switch (button) {
      case LeftShoulder: s = ps ? L"L1" : style == PadStyle::Nintendo ? L"L" : L"LB"; break;
      case RightShoulder: s = ps ? L"R1" : style == PadStyle::Nintendo ? L"R" : L"RB"; break;
      case Back: s = L"⧉"; break;
      case Start: s = L"☰"; break;
      case Guide: s = L"⌂"; break;
      case LeftStick: s = ps ? L"L3" : L"LS"; break;
      case RightStick: s = ps ? L"R3" : L"RS"; break;
      case Touchpad: s = L"TP"; break;
      case RightPaddle1: s = L"P1"; break;  // the Elite controller's names: P1/P2 right, P3/P4 left
      case RightPaddle2: s = L"P2"; break;
      case LeftPaddle1: s = L"P3"; break;
      case LeftPaddle2: s = L"P4"; break;
      default: s = L"M" + std::to_wstring(button == Misc1 ? 1 : button - Misc2 + 2); break;
    }
    D2D1_ROUNDED_RECT rr{{c.x - d * 0.82f, c.y - r * 0.78f, c.x + d * 0.82f, c.y + r * 0.78f}, r * 0.78f, r * 0.78f};
    rt->FillRoundedRectangle(rr, bf.Get());
    rt->DrawRoundedRectangle(rr, br.Get(), lw);
    label(s.c_str(), d * 0.46f);
    return;
  }

  rt->FillEllipse(D2D1::Ellipse(c, r, r), bf.Get());
  rt->DrawEllipse(D2D1::Ellipse(c, r - lw / 2, r - lw / 2), br.Get(), lw);
  if (button >= DpadUp && button <= DpadRight) {  // an arrow pointing the way
    const float deg = button == DpadUp ? 0.f : button == DpadRight ? 90.f : button == DpadDown ? 180.f : 270.f;
    const float s = d * 0.2f;
    ComPtr<ID2D1PathGeometry> g;
    ComPtr<ID2D1GeometrySink> sink;
    d2d_->CreatePathGeometry(&g);
    if (g && SUCCEEDED(g->Open(&sink))) {
      sink->BeginFigure(polar(c, s * 1.15f, deg), D2D1_FIGURE_BEGIN_FILLED);
      sink->AddLine(polar(c, s * 1.05f, deg + 135.f));
      sink->AddLine(polar(c, s * 1.05f, deg - 135.f));
      sink->EndFigure(D2D1_FIGURE_END_CLOSED);
      sink->Close();
      rt->FillGeometry(g.Get(), bi.Get());
    }
    return;
  }
  if (style == PadStyle::PlayStation && button >= South && button <= North) {
    const float s = d * 0.2f, w = d * 0.075f;
    switch (button) {
      case South:
        rt->DrawLine({c.x - s, c.y - s}, {c.x + s, c.y + s}, bi.Get(), w, round_.Get());
        rt->DrawLine({c.x - s, c.y + s}, {c.x + s, c.y - s}, bi.Get(), w, round_.Get());
        return;
      case East: rt->DrawEllipse(D2D1::Ellipse(c, s * 1.08f, s * 1.08f), bi.Get(), w); return;
      case West: rt->DrawRectangle({c.x - s, c.y - s, c.x + s, c.y + s}, bi.Get(), w, round_.Get()); return;
      case North: {
        ComPtr<ID2D1PathGeometry> g;
        ComPtr<ID2D1GeometrySink> sink;
        d2d_->CreatePathGeometry(&g);
        if (g && SUCCEEDED(g->Open(&sink))) {
          sink->BeginFigure({c.x, c.y - s * 1.12f}, D2D1_FIGURE_BEGIN_HOLLOW);
          sink->AddLine({c.x + s * 1.12f, c.y + s * 0.8f});
          sink->AddLine({c.x - s * 1.12f, c.y + s * 0.8f});
          sink->EndFigure(D2D1_FIGURE_END_CLOSED);
          sink->Close();
          rt->DrawGeometry(g.Get(), bi.Get(), w, round_.Get());
        }
        return;
      }
      default: break;
    }
  }
  const wchar_t* xboxL[4] = {L"A", L"B", L"X", L"Y"};      // South, East, West, North
  const wchar_t* nintendoL[4] = {L"B", L"A", L"Y", L"X"};  // positional on Nintendo pads
  if (button >= South && button <= North)
    label(style == PadStyle::Nintendo ? nintendoL[button] : xboxL[button], d * 0.56f);
}

void WheelRenderer::drawIcon(ID2D1RenderTarget* rt, const std::shared_ptr<const Image>& img, D2D1_POINT_2F c,
                             float size, float opacity) {
  auto bmp = bitmap(rt, img);
  if (!bmp) return;
  const float k = size / static_cast<float>(std::max(img->w, img->h));
  const float w = img->w * k, h = img->h * k;
  rt->DrawBitmap(bmp.Get(), {c.x - w / 2, c.y - h / 2, c.x + w / 2, c.y + h / 2}, opacity,
                 D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
}

// A ring sector from mid-half to mid+half degrees, with its sides pulled in so that neighbours are
// separated by a gap of constant width.
ComPtr<ID2D1PathGeometry> WheelRenderer::sector(D2D1_POINT_2F c, float rIn, float rOut, float mid, float half,
                                                float gap, bool outerOnly) {
  auto inset = [&](float rr) { return std::asin(std::min(1.f, gap / 2 / rr)) * 180.f / kPi; };
  const float o1 = mid - half + inset(rOut), o2 = mid + half - inset(rOut);
  const float i1 = mid - half + inset(rIn), i2 = mid + half - inset(rIn);
  ComPtr<ID2D1PathGeometry> g;
  ComPtr<ID2D1GeometrySink> sink;
  d2d_->CreatePathGeometry(&g);
  if (!g || FAILED(g->Open(&sink))) return nullptr;
  sink->BeginFigure(polar(c, rOut, o1), outerOnly ? D2D1_FIGURE_BEGIN_HOLLOW : D2D1_FIGURE_BEGIN_FILLED);
  sink->AddArc({polar(c, rOut, o2), {rOut, rOut}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL});
  if (!outerOnly) {
    sink->AddLine(polar(c, rIn, i2));
    sink->AddArc({polar(c, rIn, i1), {rIn, rIn}, 0, D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE, D2D1_ARC_SIZE_SMALL});
  }
  sink->EndFigure(outerOnly ? D2D1_FIGURE_END_OPEN : D2D1_FIGURE_END_CLOSED);
  sink->Close();
  return g;
}


// ---------------------------------------------------------------- frame

bool WheelRenderer::drawFrame(ID2D1DeviceContext* dc, const OverlayModel& m, float W, float H, ID2D1Bitmap* scene,
                              unsigned long long now) {
  dc->Clear(D2D1::ColorF(0, 0, 0, 0));
  // Presence: open when the model becomes visible, fade out (keeping what was shown) when it closes.
  if (m.visible) {
    if (!opened_ || closing_) {
      opened_ = true;
      closing_ = false;
      openT_ = selT_ = lastT_ = now;
      sel_ = m.highlight;
      prevSel_ = -1;
      hadScene_ = false;
      needleA_ = 0;
    }
    shown_ = m;
  } else {
    if (!opened_) return false;
    if (!closing_) {
      closing_ = true;
      closeT_ = now;
    }
    shown_.flash = m.flash;  // the use that closed the wheel, if any
    shown_.flashTick = m.flashTick;
  }
  const bool used = closing_ && shown_.flash >= 0 && shown_.flash < 10 && shown_.flash == sel_ &&
                    shown_.flashTick + 400 >= closeT_;
  const float openP = animate_ ? easeOut(since(now, openT_) / kOpenMs) : 1.f;
  float closeP = 0.f;
  if (closing_) closeP = animate_ ? std::clamp(since(now, closeT_) / (used ? kCloseUsedMs : kCloseMs), 0.f, 1.f) : 1.f;
  if (closing_ && closeP >= 1.f) {
    opened_ = closing_ = false;
    return false;
  }
  confirm_ = used ? closeP : -1.f;
  const float presence = openP * (1.f - closeP * closeP);

  int bw, bh;
  boxFor(static_cast<int>(W), static_cast<int>(H), shown_.size, bw, bh);
  const float ox = std::floor((W - bw) / 2), oy = std::floor((H - bh) / 2);
  const float R = bh / 3.0f;
  drawBackdrop(dc, W, H, scene, now, presence, {ox + bw / 2.f, oy + R * 1.42f}, R);
  D2D1_MATRIX_3X2_F base;
  dc->GetTransform(&base);
  dc->SetTransform(D2D1::Matrix3x2F::Translation(ox, oy) * *D2D1::Matrix3x2F::ReinterpretBaseType(&base));
  drawWheel(dc, shown_, static_cast<float>(bw), static_cast<float>(bh), now, H, presence);
  dc->SetTransform(base);
  return true;
}

// The running game behind the wheel: blurred, desaturated and darkened edge to edge, with a deeper
// pool behind the wheel. Until the first captured frame arrives (or without capture) only the dim.
void WheelRenderer::drawBackdrop(ID2D1DeviceContext* dc, float W, float H, ID2D1Bitmap* scene,
                                 unsigned long long now, float presence, D2D1_POINT_2F wc, float R) {
  float sceneA = 0.f;
  if (scene) {
    if (!hadScene_) {  // there from the start (captured while the button was held): no fade of its own
      hadScene_ = true;
      sceneT_ = since(now, openT_) < 40.f ? 0 : now;
    }
    sceneA = animate_ ? easeOut(since(now, sceneT_) / kSceneMs) : 1.f;
  }
  if (scene && sceneA > 0.f) {
    if (effectsDc_ != dc) {
      blur_.Reset();
      grade_.Reset();
      dc->CreateEffect(CLSID_D2D1GaussianBlur, &blur_);
      dc->CreateEffect(CLSID_D2D1ColorMatrix, &grade_);
      if (blur_ && grade_) {
        blur_->SetValue(D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION, D2D1_GAUSSIANBLUR_OPTIMIZATION_SPEED);
        blur_->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
        grade_->SetInputEffect(0, blur_.Get());
      }
      effectsDc_ = dc;
    }
    const D2D1_SIZE_F ss = scene->GetSize();
    if (blur_ && grade_ && ss.width > 0 && ss.height > 0) {
      const float fx = W / ss.width, fy = H / ss.height;
      blur_->SetInput(0, scene);
      blur_->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, 0.02f * H / fy);
      // Desaturate (keep 40 % of the colour), darken and warm slightly, fade with the wheel.
      const float s = 0.40f, d = 0.58f, a = presence * sceneA;
      const float lr = 0.2126f * (1 - s), lg = 0.7152f * (1 - s), lb = 0.0722f * (1 - s);
      const float tr = 1.0f * d, tg = 0.96f * d, tb = 0.90f * d;
      const D2D1_MATRIX_5X4_F cm = D2D1::Matrix5x4F(  // rows: input r, g, b, a, offset; columns: output r, g, b, a
          (s + lr) * tr, lr * tg, lr * tb, 0,  //
          lg * tr, (s + lg) * tg, lg * tb, 0,  //
          lb * tr, lb * tg, (s + lb) * tb, 0,  //
          0, 0, 0, a,                          //
          0, 0, 0, 0);
      grade_->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX, cm);
      D2D1_MATRIX_3X2_F base;
      dc->GetTransform(&base);
      dc->SetTransform(D2D1::Matrix3x2F::Scale(fx, fy) * *D2D1::Matrix3x2F::ReinterpretBaseType(&base));
      dc->DrawImage(grade_.Get(), D2D1_INTERPOLATION_MODE_LINEAR);
      dc->SetTransform(base);
    }
  }
  ComPtr<ID2D1SolidColorBrush> dim;
  dc->CreateSolidColorBrush(col(0, 0, 0, (0.40f - 0.22f * sceneA) * presence), &dim);
  if (dim) dc->FillRectangle({0, 0, W, H}, dim.Get());
  auto radial = [&](D2D1_POINT_2F c, float rx, float ry, std::initializer_list<D2D1_GRADIENT_STOP> st) {
    ComPtr<ID2D1GradientStopCollection> sc;
    ComPtr<ID2D1RadialGradientBrush> b;
    dc->CreateGradientStopCollection(st.begin(), static_cast<UINT32>(st.size()), &sc);
    if (sc) dc->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(c, {0, 0}, rx, ry), sc.Get(), &b);
    if (b) dc->FillRectangle({0, 0, W, H}, b.Get());
  };
  const float p = presence;
  radial({W / 2, H / 2}, W * 0.72f, H * 0.80f,  // vignette towards the window's edges
         {{0.f, col(0, 0, 0, 0)}, {0.55f, col(0, 0, 0, 0.10f * p)}, {1.f, col(0, 0, 0, 0.55f * p)}});
  radial({wc.x, wc.y + R * 0.1f}, R * 1.8f, R * 1.65f,  // a deeper pool behind the wheel
         {{0.f, col(0, 0, 0, 0.42f * p)}, {0.62f, col(0, 0, 0, 0.26f * p)}, {1.f, col(0, 0, 0, 0)}});
}

void WheelRenderer::drawWheel(ID2D1DeviceContext* rt, const OverlayModel& m, float w, float h,
                              unsigned long long now, float gameH, float presence) {
  useFont(m.fontFace);
  u_ = std::max(0.5f, gameH / 768.f);
  const float u = u_;
  const float R = h / 3.0f;
  const float r = R * 0.46f;  // inner radius of the sectors
  const D2D1_POINT_2F c{w / 2, R * 1.42f};
  const float gap = std::max(2.f, 5.f * u);
  const UiLang lang = m.lang;
  auto brush = [&](D2D1_COLOR_F k) {
    ComPtr<ID2D1SolidColorBrush> b;
    rt->CreateSolidColorBrush(k, &b);
    return b;
  };

  // ---- selection and needle state
  if (m.highlight != sel_ && !closing_) {
    prevSel_ = sel_;
    sel_ = m.highlight;
    selT_ = now;
  }
  const float dt = std::min(50.f, since(now, lastT_));
  lastT_ = now;
  const float selP = animate_ ? easeOut(since(now, selT_) / kSelectMs) : 1.f;
  const float selSpring = animate_ ? easeOutBack(since(now, selT_) / kSpringMs) : 1.f;
  {
    // The needle follows the stick itself while it is pushed, else rests on the chosen slot.
    const bool aim = m.pointer >= 0 || sel_ >= 0;
    const float target = m.pointer >= 0 ? static_cast<float>(m.pointer) : sel_ * 36.f;
    if (aim && needleA_ < 0.05f) needle_ = target;
    else if (aim) needle_ += angleDelta(needle_, target) * (animate_ ? 1.f - std::exp(-dt / kNeedleMs) : 1.f);
    needleA_ += ((aim ? 1.f : 0.f) - needleA_) * (animate_ ? 1.f - std::exp(-dt / 35.f) : 1.f);
  }
  auto lift = [&](int i) { return i == sel_ ? selP : i == prevSel_ ? 1.f - selP : 0.f; };
  const float pulse = confirm_ >= 0.f ? std::sin(std::min(1.f, confirm_ * 1.6f) * kPi) : 0.f;

  // ---- presence: grow in on open, settle out on close; one layer carries the opacity
  D2D1_MATRIX_3X2_F base;
  rt->GetTransform(&base);
  ComPtr<ID2D1Layer> layer;
  const float openP = animate_ ? easeOut(since(now, openT_) / kOpenMs) : 1.f;
  const float scale = closing_ ? (confirm_ >= 0.f ? 1.f + 0.015f * pulse : 1.f - 0.03f * (1.f - presence))
                               : 0.96f + 0.04f * openP;
  if (scale != 1.f)
    rt->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale, c) * *D2D1::Matrix3x2F::ReinterpretBaseType(&base));
  if (presence < 1.f) {
    rt->CreateLayer(&layer);
    if (layer)
      rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                          D2D1::IdentityMatrix(), presence),
                    layer.Get());
  }

  ComPtr<ID2D1BitmapBrush> marble;
  if (auto bmp = bitmap(rt, m.art.marble)) {
    rt->CreateBitmapBrush(bmp.Get(),
                          D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_MIRROR, D2D1_EXTEND_MODE_MIRROR,
                                                      D2D1_BITMAP_INTERPOLATION_MODE_LINEAR),
                          &marble);
    if (marble) marble->SetTransform(D2D1::Matrix3x2F::Scale(u, u));
  }

  if (m.art.hud() && marble) {  // the game's own pictures are there: the wheel is the HUD's compass
    drawCompass(rt, m, w, h, now, c, R, selP, selSpring, pulse, marble.Get());
    if (layer) rt->PopLayer();
    rt->SetTransform(base);
    return;
  }

  // ---- header: a tracked small-caps title, the save it shows below
  {
    const float hy = c.y - R - R * 0.235f;
    caps(rt, tr(lang, L"Quick slots", L"Schnellzugriff", L"Szybkie sloty"), {c.x, hy}, kCaps * u, alpha(kGold, 0.95f));
    if (!m.live) {  // read from a save: say which, it may be behind the game
      std::wstring sub = m.saveTime.empty() ? std::wstring(tr(lang, L"No save read yet", L"Noch kein Spielstand gelesen", L"Nie wczytano jeszcze zapisu"))
                                            : std::wstring(tr(lang, L"As of save ", L"Stand: Spielstand ", L"Stan z zapisu ")) + m.saveTime;
      const float sy = hy + kCaps * u * 1.25f;
      text(rt, sub, {0, sy - kSmall * u, w, sy + kSmall * u}, kSmall * u, false, alpha(kTextDim, 0.9f), false, true);
    }
  }

  // ---- warm light under the selected sector (brighter while a use confirms)
  for (int i = 0; i < 10; ++i)
    if (float l = lift(i); l > 0.f)
      glow(rt, polar(c, R * 0.74f, i * 36.f), R * (0.58f + 0.12f * pulse),
           col(236, 192, 112, (0.36f + 0.4f * (i == sel_ ? pulse : 0.f)) * l));

  // ---- sectors: smoked glass with a hairline gold edge; the selected one lifts and shows the marble
  ComPtr<ID2D1RadialGradientBrush> glass;
  {
    D2D1_GRADIENT_STOP stops[] = {{0.f, col(8, 8, 7, 0.86f)}, {r / R, col(8, 8, 7, 0.86f)}, {1.f, col(21, 20, 18, 0.74f)}};
    ComPtr<ID2D1GradientStopCollection> sc;
    rt->CreateGradientStopCollection(stops, 3, &sc);
    if (sc) rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(c, {0, 0}, R, R), sc.Get(), &glass);
  }
  ComPtr<ID2D1RadialGradientBrush> depth;  // darkens the selection's inner edge
  {
    D2D1_GRADIENT_STOP stops[] = {{0.f, col(0, 0, 0, 0.55f)}, {r / R, col(0, 0, 0, 0.55f)}, {1.f, col(0, 0, 0, 0.f)}};
    ComPtr<ID2D1GradientStopCollection> sc;
    rt->CreateGradientStopCollection(stops, 3, &sc);
    if (sc) rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(c, {0, 0}, R * 1.05f, R * 1.05f), sc.Get(), &depth);
  }
  auto off = brush(col(8, 7, 6, 0.5f));
  const float iconBase = std::min(64.f * u, R * 0.34f);  // Gothic 3 item icons are 64 px at 768 lines
  for (int i = 0; i < 10; ++i) {
    // Staggered entry: clockwise from slot 1, each sector slides in from slightly further out.
    const float v = animate_ && !closing_ ? easeOut((since(now, openT_) - kStaggerMs * i) / kSectorMs) : 1.f;
    if (v <= 0.f) continue;
    const float a = i * 36.f, l = lift(i);
    const bool bound = m.slotBound[static_cast<size_t>(i)];
    const D2D1_POINT_2F sc = polar(c, R * (0.035f * l + 0.06f * (1.f - v)), a);
    const float rOut = R * (1.f + 0.015f * l);
    auto g = sector(sc, r, rOut, a, 18.f, gap);
    if (!g) continue;
    if (bound && glass) {
      glass->SetOpacity(v);
      rt->FillGeometry(g.Get(), glass.Get());
    } else if (off) {
      off->SetOpacity(v);
      rt->FillGeometry(g.Get(), off.Get());
    }
    if (l > 0.f) {
      if (marble) {
        marble->SetOpacity(l * v);
        rt->FillGeometry(g.Get(), marble.Get());
        marble->SetOpacity(1.f);
      } else {
        rt->FillGeometry(g.Get(), brush(alpha(kTeal, l * v)).Get());
      }
      if (depth) {
        depth->SetOpacity(l * v);
        rt->FillGeometry(g.Get(), depth.Get());
      }
    }
    rt->DrawGeometry(g.Get(), brush(alpha(mix(kLine, kGoldHi, l), (0.28f + 0.6f * l) * v)).Get(), (1.f + 0.4f * l) * u);
    if (l > 0.f) {  // the selected slot's outer edge lights up; round caps end exactly at its corners
      const float ew = (2.6f + 1.4f * pulse) * u;
      if (auto edge = sector(sc, r, rOut, a, 18.f, gap + ew, true)) {
        rt->DrawGeometry(edge.Get(), brush(col(240, 200, 120, 0.16f * l * v)).Get(), ew * 3.2f, round_.Get());
        rt->DrawGeometry(edge.Get(), brush(alpha(kGoldHi, l * v)).Get(), ew, round_.Get());
      }
    }

    // Number on the rim, content in the middle.
    const D2D1_POINT_2F pn = polar(sc, R * 0.915f, a);
    const D2D1_COLOR_F numCol = bound ? mix(alpha(kGold, 0.62f), kGoldHi, l) : alpha(kTextDim, 0.32f);
    text(rt, std::to_wstring(i + 1), {pn.x - R * 0.1f, pn.y - kSmall * u, pn.x + R * 0.1f, pn.y + kSmall * u},
         kSmall * u, false, alpha(numCol, v), false);
    const D2D1_POINT_2F pc = polar(sc, R * 0.70f, a);
    const auto& icon = m.slotIcons[static_cast<size_t>(i)];
    if (icon) {
      const float spring = i == sel_ ? selSpring : l;  // the chosen icon springs up, the last one settles
      glow(rt, pc, iconBase * 0.62f, col(240, 200, 120, (0.22f + 0.3f * (i == sel_ ? pulse : 0.f)) * l));
      const float is = iconBase * (1.f + 0.14f * spring + 0.12f * (i == sel_ ? pulse : 0.f));
      drawIcon(rt, icon, pc, is, (bound ? 0.8f + 0.2f * l : 0.32f) * v);
      // How many: in the icon's lower right corner, as Gothic 3's inventory shows stacks.
      if (const int n = m.slotAmounts[static_cast<size_t>(i)]; n > 1)
        count(rt, n, {pc.x + is * 0.47f, pc.y + is * 0.36f}, kSmall * u * (1.f + 0.1f * l),
              alpha(mix(kText, kTextHi, l), (bound ? 0.92f : 0.4f) * v));
    } else if (!m.slotNames[static_cast<size_t>(i)].empty()) {
      // Without the game's icons: the name, kept clear of the number further out.
      const float bw = R * 0.34f, bh = R * 0.22f;
      const D2D1_POINT_2F pt = polar(sc, R * 0.655f, a);
      float nameH = 0;
      auto name = fitLayout(m.slotNames[static_cast<size_t>(i)], bw, bh, kLabel * u, kMin * u, 2, false, nameH);
      if (name)
        rt->DrawTextLayout({pt.x - bw / 2, pt.y - nameH / 2}, name.Get(),
                           brush(alpha(bound ? mix(alpha(kText, 0.85f), kTextHi, l) : alpha(kTextDim, 0.45f), v)).Get());
    } else {  // empty slot: a faint socket
      rt->DrawEllipse(D2D1::Ellipse(pc, 6.f * u, 6.f * u), brush(alpha(kLine, (bound ? 0.22f : 0.12f) * v)).Get(), u);
    }
  }

  // ---- centre: dark disc with a whisper of marble, and the needle
  const float rd = r - gap * 1.3f;
  {
    D2D1_GRADIENT_STOP stops[] = {{0.f, col(18, 16, 13, 0.80f)}, {1.f, col(8, 7, 6, 0.92f)}};
    ComPtr<ID2D1GradientStopCollection> sc;
    ComPtr<ID2D1RadialGradientBrush> disc;
    rt->CreateGradientStopCollection(stops, 2, &sc);
    if (sc) rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(c, {0, 0}, rd, rd), sc.Get(), &disc);
    const auto e = D2D1::Ellipse(c, rd, rd);
    if (disc) rt->FillEllipse(e, disc.Get());
    if (marble) {
      marble->SetOpacity(0.32f);
      rt->FillEllipse(e, marble.Get());
      marble->SetOpacity(1.f);
    }
    rt->DrawEllipse(e, brush(alpha(kLine, 0.4f)).Get(), u);
  }
  if (needleA_ > 0.01f) {
    ComPtr<ID2D1PathGeometry> arc, notch;
    ComPtr<ID2D1GeometrySink> sink;
    d2d_->CreatePathGeometry(&arc);
    d2d_->CreatePathGeometry(&notch);
    if (arc && SUCCEEDED(arc->Open(&sink))) {
      sink->BeginFigure(polar(c, rd, needle_ - 13.f), D2D1_FIGURE_BEGIN_HOLLOW);
      sink->AddArc({polar(c, rd, needle_ + 13.f), {rd, rd}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL});
      sink->EndFigure(D2D1_FIGURE_END_OPEN);
      sink->Close();
    }
    sink.Reset();
    if (notch && SUCCEEDED(notch->Open(&sink))) {  // a small notch pointing out
      const float nd = 4.5f * u / rd * 180.f / kPi;
      sink->BeginFigure(polar(c, rd + 5.5f * u, needle_), D2D1_FIGURE_BEGIN_FILLED);
      sink->AddLine(polar(c, rd, needle_ + nd));
      sink->AddLine(polar(c, rd, needle_ - nd));
      sink->EndFigure(D2D1_FIGURE_END_CLOSED);
      sink->Close();
    }
    auto b = brush(alpha(kGoldHi, needleA_));
    if (arc) {  // soft light along the arc, then the arc itself
      rt->DrawGeometry(arc.Get(), brush(col(240, 200, 120, 0.10f * needleA_)).Get(), 11.f * u, round_.Get());
      rt->DrawGeometry(arc.Get(), brush(col(240, 200, 120, 0.16f * needleA_)).Get(), 6.f * u, round_.Get());
      rt->DrawGeometry(arc.Get(), b.Get(), 2.6f * u, round_.Get());
    }
    if (notch) {
      rt->FillGeometry(notch.Get(), b.Get());
      rt->DrawGeometry(notch.Get(), b.Get(), 1.2f * u, round_.Get());
    }
  }

  // Centre text: slot label, item name, and how to use it; new text eases in.
  {
    const float ta = sel_ >= 0 || prevSel_ >= 0 ? 0.3f + 0.7f * selP : 1.f;
    const float dy = 5.f * u * (1.f - selP);
    const float tw = rd * 1.55f;
    std::wstring name;
    D2D1_COLOR_F nameCol = kTextHi;
    bool bold = true;
    float size = kName;
    if (sel_ >= 0) {
      caps(rt, std::wstring(tr(lang, L"Slot ", L"Platz ", L"Slot ")) + std::to_wstring(sel_ + 1), {c.x, c.y - R * 0.185f + dy},
           kCaps * u * 0.93f, alpha(kGold, 0.9f * ta));
      name = m.slotNames[static_cast<size_t>(sel_)];
      if (!m.slotBound[static_cast<size_t>(sel_)]) {
        name = tr(lang, L"Adanos has no key for this slot", L"Adanos hat keine Taste für diesen Platz", L"Adanos nie ma klawisza dla tego slotu");
        nameCol = kTextDim, bold = false, size = kLabel;
      } else if (name.empty()) {
        name = tr(lang, L"Empty", L"Leer", L"Pusty");
        nameCol = kTextDim, bold = false, size = kBody;
      }
    } else {
      name = tr(lang, L"Choose a slot", L"Platz wählen", L"Wybierz slot");
      nameCol = kTextDim, bold = false, size = kBody;
    }
    float th = 0;
    auto l = fitLayout(name, tw, R * 0.25f, size * u, kMin * u, 3, bold, th);
    if (l) {
      const D2D1_POINT_2F at{c.x - tw / 2, c.y - R * 0.015f - th / 2 + dy};
      rt->DrawTextLayout({at.x + u, at.y + u}, l.Get(), brush(col(0, 0, 0, 0.7f * ta)).Get());
      rt->DrawTextLayout(at, l.Get(), brush(alpha(nameCol, ta)).Get());
    }
  }
  {
    std::wstring hint = tr(lang, L"Release to use", L"Loslassen zum Benutzen", L"Puść, aby użyć");
    float hs = kSmall * u, gd = 21.f * u, gp = 7.f * u;
    float tw = textWidth(hint, hs, false);
    const float gw = glyphWidth(m.wheelButton, gd);
    float total = gw + gp + tw;
    const float avail = rd * 1.5f;
    if (total > avail) {
      const float k = avail / total;
      hs *= k, gd *= k, gp *= k, tw *= k;
      total = avail;
    }
    tw = textWidth(hint, hs, false);  // measured again at the final size: never trimmed
    total = gw * (hs / (kSmall * u)) + gp + tw;
    const float x0 = c.x - total / 2, y = c.y + R * 0.215f;
    const float gws = total - gp - tw;
    glyph(rt, m.wheelButton, m.style, {x0 + gws / 2, y}, gd, 1.f, false);
    text(rt, hint, {x0 + gws + gp - 4 * u, y - hs, x0 + total + 4 * u, y + hs}, hs, false, kTextDim, false);
  }

  // ---- shortcut row: one floating glass capsule, hairline-divided
  const std::vector<RowItem> items = rowItems(m, now);
  const int n = static_cast<int>(items.size());
  float fs = kLabel * u, gd = 24.f * u, ic = 30.f * u, gp = 7.f * u, sep = 17.f * u, barH = 46.f * u, pad = 20.f * u;
  std::vector<float> widths(items.size());
  auto measure = [&] {
    float total = 0;
    for (int k = 0; k < n; ++k) {
      widths[k] = glyphWidth(items[k].button, gd) + gp + (items[k].icon ? ic + gp * 0.7f : 0) +
                  textWidth(items[k].label, fs, false);
      total += widths[k] + (k ? 2 * sep : 0);
    }
    return total;
  };
  float total = measure();
  if (total + 2 * pad > w * 0.96f) {  // a small wheel in a big window: scale the row down to fit
    const float k = (w * 0.96f) / (total + 2 * pad);
    fs *= k, gd *= k, ic *= k, gp *= k, sep *= k, barH *= k, pad *= k;
    total = measure();
  }
  if (n > 0) {
    const float rowIn = animate_ && !closing_ ? easeOut((since(now, openT_) - kRowDelayMs) / kRowMs) : 1.f;
    const float y = std::min(c.y + R + R * 0.30f, h - barH / 2 - 2) + 8.f * u * (1.f - rowIn);
    D2D1_ROUNDED_RECT cap{{c.x - total / 2 - pad, y - barH / 2, c.x + total / 2 + pad, y + barH / 2}, barH / 2, barH / 2};
    rt->FillRoundedRectangle(cap, brush(col(10, 9, 8, 0.66f * rowIn)).Get());
    rt->DrawRoundedRectangle(cap, brush(alpha(kLine, 0.3f * rowIn)).Get(), u);
    float x = c.x - total / 2;
    for (int k = 0; k < n; ++k) {
      const RowItem& it = items[k];
      const float a = (it.bound && it.amount != 0 ? 1.f : 0.45f) * rowIn;  // none left: dimmed
      const float gw = glyphWidth(it.button, gd);
      glyph(rt, it.button, m.style, {x + gw / 2, y}, gd, a, it.lit);
      float tx = x + gw + gp;
      if (it.icon) {
        const float is = it.lit ? ic * 1.15f : ic;
        drawIcon(rt, it.icon, {tx + ic / 2, y}, is, a);
        if (it.amount >= 0)
          count(rt, it.amount, {tx + ic / 2 + is * 0.52f, y + is * 0.34f}, fs * 0.8f, alpha(it.lit ? kTextHi : kText, a));
        tx += ic + gp * 0.7f;
      }
      text(rt, it.label, {tx - 2, y - fs, x + widths[k] + 2, y + fs}, fs, false, alpha(it.lit ? kTextHi : kText, a),
           false);
      x += widths[k];
      if (k + 1 < n) {
        rt->DrawLine({x + sep, y - barH * 0.26f}, {x + sep, y + barH * 0.26f}, brush(alpha(kLine, 0.25f * rowIn)).Get(), u);
        x += 2 * sep;
      }
    }
  }

  if (layer) rt->PopLayer();
  rt->SetTransform(base);
}

// ---------------------------------------------------------------- the compass's look

namespace {
const D2D1_COLOR_F kHudNumber = col(216, 206, 172);  // quick-slot numbers on the HUD
const D2D1_COLOR_F kHudCount = col(228, 198, 108);   // stack counts on the HUD
const D2D1_COLOR_F kMetalEdge = col(8, 16, 12, 0.85f);  // the dark line around the compass's metal

// The HUD's light falls from the upper left: its direction on screen (y down) and its angle (clockwise
// from up), as the compass is lit.
const D2D1_POINT_2F kLight{-0.574f, -0.819f};
constexpr float kLightDeg = 325.f;

// Where the compass picture (g3_hud_icon_misc_compass.tga) has its metal, as fractions of its radius,
// measured inside the dark edges: the rim, the inner ring, and the spokes (16 of them, from north) with
// their half width and how far their middle sits clockwise of the exact angle.
constexpr float kRimIn = 0.915f, kRimOut = 0.994f, kRingIn = 0.471f, kRingOut = 0.523f;
constexpr float kSpokeFrom = 0.60f, kSpokeTo = 0.85f, kSpokeHalf = 0.024f, kSpokeShift = -0.003f;

// Adds the picture's premultiplied colour at (x, y), pixel centres at whole numbers, bilinearly.
void addSample(const Image& img, float x, float y, float acc[4]) {
  const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
  const float fx = x - x0, fy = y - y0;
  for (int j = 0; j < 2; ++j)
    for (int i = 0; i < 2; ++i) {
      const int xi = std::clamp(x0 + i, 0, img.w - 1), yj = std::clamp(y0 + j, 0, img.h - 1);
      const float k = (i ? fx : 1.f - fx) * (j ? fy : 1.f - fy);
      const uint8_t* p = &img.px[(static_cast<size_t>(yj) * img.w + xi) * 4];
      acc[0] += k * p[2], acc[1] += k * p[1], acc[2] += k * p[0], acc[3] += k * p[3];
    }
}
D2D1_COLOR_F unpremultiplied(const float acc[4]) {
  if (acc[3] <= 0.f) return col(120, 104, 70);
  return D2D1::ColorF(std::min(1.f, acc[0] / acc[3]), std::min(1.f, acc[1] / acc[3]), std::min(1.f, acc[2] / acc[3]));
}
}  // namespace

void WheelRenderer::readMetal(const Image& cp) {
  metalFor_ = &cp;
  stops_.clear();
  // The compass's centre and radius, from its opaque extent across the middle.
  auto opaque = [&](int x, int y) { return cp.px[(static_cast<size_t>(y) * cp.w + x) * 4 + 3] >= 128; };
  int l = 0, r = cp.w - 1, t = 0, b = cp.h - 1;
  while (l < r && !opaque(l, cp.h / 2)) ++l;
  while (r > l && !opaque(r, cp.h / 2)) --r;
  while (t < b && !opaque(cp.w / 2, t)) ++t;
  while (b > t && !opaque(cp.w / 2, b)) --b;
  const D2D1_POINT_2F cc{(l + r) / 2.f, (t + b) / 2.f};
  const float ro = (r - l + 1 + b - t + 1) / 4.f;

  // Rim and inner ring: at each position across, the colour where the metal faces the light by d, on
  // both sides of the light's direction, smoothed over 20 degrees. The inner ring is read between the
  // spokes that cross it.
  for (int kind = 0; kind < 2; ++kind)
    for (int fi = 0; fi < kMetalF; ++fi) {
      const float f = fi / static_cast<float>(kMetalF - 1);
      const float rad = ro * (kind == 0 ? kRimIn + f * (kRimOut - kRimIn) : kRingIn + f * (kRingOut - kRingIn));
      for (int di = 0; di < kMetalD; ++di) {
        const float d = -1.f + 2.f * di / (kMetalD - 1);
        const float th = std::acos(d) * 180.f / kPi;
        float acc[4] = {};
        for (int side = -1; side <= 1; side += 2)
          for (int j = -5; j <= 5; ++j) {
            const float deg = kLightDeg + side * th + j * 2.f;
            const float m = std::fmod(std::fmod(deg, 22.5f) + 22.5f, 22.5f);
            if (kind == 1 && (m < 5.f || m > 17.5f)) continue;
            for (float dr = -0.4f; dr <= 0.41f; dr += 0.4f) {
              const D2D1_POINT_2F p = polar(cc, rad + dr, deg);
              addSample(cp, p.x, p.y, acc);
            }
          }
        metal_.ring[kind][fi][di] = unpremultiplied(acc);
      }
    }
  // Spokes: across, averaged over all sixteen along their free length.
  for (int si = 0; si < kMetalD; ++si) {
    const float s = -1.f + 2.f * si / (kMetalD - 1);
    const float off = ro * (kSpokeShift + s * kSpokeHalf);
    float acc[4] = {};
    for (int k = 0; k < 16; ++k) {
      const float deg = k * 22.5f, rad = deg * kPi / 180.f;
      const D2D1_POINT_2F side{std::cos(rad), std::sin(rad)};
      for (float q = kSpokeFrom; q <= kSpokeTo; q += 1.f / ro) {
        const D2D1_POINT_2F p = polar(cc, q * ro, deg);
        addSample(cp, p.x + side.x * off, p.y + side.y * off, acc);
      }
    }
    metal_.spoke[si] = unpremultiplied(acc);
  }
}

ID2D1GradientStopCollection* WheelRenderer::brassStops(ID2D1RenderTarget* rt, int key, int kind, float f, float d) {
  useTarget(rt);
  auto& sc = stops_[key];
  if (!sc) {
    D2D1_GRADIENT_STOP st[kMetalD];
    const float x = std::clamp(f, 0.f, 1.f) * (kMetalF - 1);
    const int f0 = std::min(static_cast<int>(x), kMetalF - 2);
    for (int j = 0; j < kMetalD; ++j) {
      const float t = j / static_cast<float>(kMetalD - 1);
      D2D1_COLOR_F k;
      if (kind < 2) {
        k = mix(metal_.ring[kind][f0][j], metal_.ring[kind][f0 + 1][j], x - f0);
      } else {  // the spoke's side towards the light is brighter, the other darker
        const float g = std::clamp(1.f + 0.3f * (2.f * t - 1.f) * d, 0.f, 2.f);
        k = metal_.spoke[j];
        k = {std::min(1.f, k.r * g), std::min(1.f, k.g * g), std::min(1.f, k.b * g), 1.f};
      }
      st[j] = {t, k};
    }
    rt->CreateGradientStopCollection(st, kMetalD, &sc);
  }
  return sc.Get();
}

void WheelRenderer::brassRing(ID2D1RenderTarget* rt, D2D1_POINT_2F c, float r0, float r1, int kind, int key) {
  // Thin concentric bands, about a pixel each. Along a band, how much it faces the light changes linearly
  // with the distance along the light's direction, which a linear gradient draws exactly.
  const int n = std::clamp(static_cast<int>(std::lround(r1 - r0)), 4, 16);
  const float bw = (r1 - r0) / n;
  for (int k = 0; k < n; ++k) {
    const float rb = r0 + bw * (k + 0.5f);
    ComPtr<ID2D1LinearGradientBrush> b;
    if (auto* sc = brassStops(rt, key * 100000 + n * 100 + k, kind, (k + 0.5f) / n, 0.f))
      rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({c.x - kLight.x * rb, c.y - kLight.y * rb},
                                                                        {c.x + kLight.x * rb, c.y + kLight.y * rb}),
                                    sc, &b);
    if (b) rt->DrawEllipse(D2D1::Ellipse(c, rb, rb), b.Get(), bw * 1.3f);
  }
  ComPtr<ID2D1SolidColorBrush> edge;
  rt->CreateSolidColorBrush(kMetalEdge, &edge);
  if (edge) {
    const float lw = std::max(0.8f, 0.7f * u_);
    rt->DrawEllipse(D2D1::Ellipse(c, r0, r0), edge.Get(), lw);
    rt->DrawEllipse(D2D1::Ellipse(c, r1, r1), edge.Get(), lw);
  }
}

void WheelRenderer::brassSpoke(ID2D1RenderTarget* rt, D2D1_POINT_2F c, float a, float b, float deg, float hw,
                               int key) {
  const float t = deg * kPi / 180.f;
  const D2D1_POINT_2F side{std::cos(t), std::sin(t)};  // clockwise, across the spoke
  auto at = [&](float r, float s) {
    const D2D1_POINT_2F p = polar(c, r, deg);
    return D2D1::Point2F(p.x + side.x * hw * s, p.y + side.y * hw * s);
  };
  ComPtr<ID2D1LinearGradientBrush> br;
  if (auto* sc = brassStops(rt, key, 2, 0.f, side.x * kLight.x + side.y * kLight.y))
    rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(at(a, -1.f), at(a, 1.f)), sc, &br);
  if (br) rt->DrawLine(polar(c, a, deg), polar(c, b, deg), br.Get(), 2.f * hw);  // flat ends: a bar
  ComPtr<ID2D1SolidColorBrush> edge;
  rt->CreateSolidColorBrush(kMetalEdge, &edge);
  if (edge) {
    const float lw = std::max(0.8f, 0.6f * u_);
    rt->DrawLine(at(a, -1.f), at(b, -1.f), edge.Get(), lw);
    rt->DrawLine(at(a, 1.f), at(b, 1.f), edge.Get(), lw);
  }
}

void WheelRenderer::barCapsule(ID2D1RenderTarget* rt, const OverlayModel& m, const D2D1_RECT_F& r, float opacity) {
  auto bmp = bitmap(rt, m.art.bar);
  if (!bmp) return;
  const float bw = static_cast<float>(m.art.bar->w), bh = static_cast<float>(m.art.bar->h);
  const float cap = std::min(18.f, bw / 4), k = (r.bottom - r.top) / bh, dcap = cap * k;
  const auto mode = D2D1_BITMAP_INTERPOLATION_MODE_LINEAR;
  const D2D1_RECT_F src[3] = {{0, 0, cap, bh}, {cap, 0, bw - cap, bh}, {bw - cap, 0, bw, bh}};
  const D2D1_RECT_F dst[3] = {{r.left, r.top, r.left + dcap, r.bottom},
                              {r.left + dcap, r.top, r.right - dcap, r.bottom},
                              {r.right - dcap, r.top, r.right, r.bottom}};
  for (int i = 0; i < 3; ++i) rt->DrawBitmap(bmp.Get(), dst[i], opacity, mode, src[i]);
}

// The wheel built like the HUD's compass: ten panes of dark teal glass (the dialog marble) in a frame of
// the compass's rounded brass, a rim, spokes and an inner ring, lit from the upper left like everything
// on Gothic 3's HUD and casting its shadow on the glass. The compass needle's fleur-de-lis rides the
// inner ring as the pointer. The chosen pane is lit from within and its frame catches the light; panes
// of what the hero wears or holds are blue, as the HUD's cells are; numbers and counts are the HUD's.
// The shortcuts sit in the quick-slot bar's own capsule.
void WheelRenderer::drawCompass(ID2D1DeviceContext* rt, const OverlayModel& m, float w, float h,
                                unsigned long long now, D2D1_POINT_2F c, float R, float selP, float selSpring,
                                float pulse, ID2D1BitmapBrush* marble) {
  const float u = u_;
  const UiLang lang = m.lang;
  auto brush = [&](D2D1_COLOR_F k) {
    ComPtr<ID2D1SolidColorBrush> b;
    rt->CreateSolidColorBrush(k, &b);
    return b;
  };
  auto radial = [&](D2D1_POINT_2F at, float radius, std::initializer_list<D2D1_GRADIENT_STOP> stops) {
    ComPtr<ID2D1GradientStopCollection> sc;
    ComPtr<ID2D1RadialGradientBrush> b;
    rt->CreateGradientStopCollection(stops.begin(), static_cast<UINT32>(stops.size()), &sc);
    if (sc) rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(at, {0, 0}, radius, radius), sc.Get(), &b);
    return b;
  };
  auto lift = [&](int i) { return i == sel_ ? selP : i == prevSel_ ? 1.f - selP : 0.f; };
  auto entry = [&](int i) {  // staggered: clockwise from slot 1
    return animate_ && !closing_ ? easeOut((since(now, openT_) - kStaggerMs * i) / kSectorMs) : 1.f;
  };

  if (m.art.compass.get() != metalFor_) readMetal(*m.art.compass);
  // The frame in the compass's proportions (rim, inner ring and spokes as 1 : 0.8 : 0.55), in GUI pixels
  // like the text, so its lines stay as fine as the HUD's at any wheel size.
  const float rw = 6.f * u, iw = 4.6f * u, sw = 3.2f * u;
  const float rimIn = R - rw * 0.25f, rimOut = R + rw * 0.75f;  // the rim; the panes end under it, at R
  const float ri = R * 0.46f, ringIn = ri - iw / 2, ringOut = ri + iw / 2;  // the inner ring
  const D2D1_POINT_2F cs{c.x - kLight.x * 1.6f * u, c.y - kLight.y * 1.6f * u};  // the frame's shadow

  // ---- "as of save" above the wheel when the slots are not the running game's
  if (!m.live) {
    std::wstring sub = m.saveTime.empty() ? std::wstring(tr(lang, L"No save read yet", L"Noch kein Spielstand gelesen", L"Nie wczytano jeszcze zapisu"))
                                          : std::wstring(tr(lang, L"As of save ", L"Stand: Spielstand ", L"Stan z zapisu ")) + m.saveTime;
    const float sy = c.y - rimOut - R * 0.075f;
    text(rt, sub, {0, sy - kSmall * u, w, sy + kSmall * u}, kSmall * u, false, alpha(kTextDim, 0.9f), false, true);
  }

  // ---- the glass: ten panes, teal; blue under what the hero wears or holds; near black without a key
  for (int i = 0; i < 10; ++i) {
    const float v = entry(i);
    if (v <= 0.f) continue;
    const size_t si = static_cast<size_t>(i);
    const float a = i * 36.f, l = lift(i);
    const bool bound = m.slotBound[si], worn = m.slotEquipped[si];
    auto g = sector(c, ri, R, a, 18.f, 0.f);
    if (!g) continue;
    const D2D1_COLOR_F base = !bound ? col(4, 9, 8, 0.80f) : worn ? col(8, 24, 50, 0.74f) : col(6, 24, 20, 0.64f);
    rt->FillGeometry(g.Get(), brush(alpha(base, v)).Get());
    marble->SetOpacity(((!bound ? 0.14f : worn ? 0.28f : 0.42f) + 0.45f * l) * v);
    rt->FillGeometry(g.Get(), marble);
    if (l > 0.f) {  // lit from within: warm behind the item, teal towards the frame
      const float k = l * v * (1.f + 0.6f * (i == sel_ ? pulse : 0.f));
      if (auto b = radial(polar(c, R * 0.72f, a), R * 0.46f,
                          {{0.f, col(250, 222, 160, 0.34f * k)}, {0.45f, col(110, 196, 166, 0.16f * k)},
                           {1.f, col(80, 160, 140, 0.f)}}))
        rt->FillGeometry(g.Get(), b.Get());
    }
  }
  marble->SetOpacity(1.f);
  {  // the centre: darker glass under the text, deepest at its edge
    const auto disc = D2D1::Ellipse(c, ri, ri);
    rt->FillEllipse(disc, brush(col(4, 15, 13, 0.86f)).Get());
    marble->SetOpacity(0.2f);
    rt->FillEllipse(disc, marble);
    marble->SetOpacity(1.f);
    if (auto b = radial(c, ri, {{0.f, col(0, 0, 0, 0.f)}, {0.7f, col(0, 0, 0, 0.12f)}, {1.f, col(0, 0, 0, 0.5f)}}))
      rt->FillEllipse(disc, b.Get());
  }
  {  // a faint reflection on the glass, from above
    D2D1_GRADIENT_STOP stops[] = {{0.f, col(255, 255, 255, 0.07f)}, {1.f, col(255, 255, 255, 0.f)}};
    ComPtr<ID2D1GradientStopCollection> sc;
    ComPtr<ID2D1LinearGradientBrush> b;
    rt->CreateGradientStopCollection(stops, 2, &sc);
    if (sc) rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({c.x, c.y - R}, {c.x, c.y}), sc.Get(), &b);
    if (b) rt->FillEllipse(D2D1::Ellipse(c, R, R), b.Get());
  }

  // ---- the pointer: the compass needle's fleur-de-lis on the inner ring, turning to the stick; its foot
  // goes under the ring
  if (needleA_ > 0.01f)
    if (auto bmp = bitmap(rt, m.art.needle)) {
      const float top = ri + R * 0.135f, foot = ri - iw * 0.35f;
      const float nw = (top - foot) * m.art.needle->w / static_cast<float>(m.art.needle->h);
      D2D1_MATRIX_3X2_F cur;
      rt->GetTransform(&cur);
      rt->SetTransform(D2D1::Matrix3x2F::Rotation(needle_, c) * cur);
      glow(rt, {c.x, c.y - (top + foot) / 2}, (top - foot) * 0.75f, col(250, 214, 140, 0.2f * needleA_));
      rt->DrawBitmap(bmp.Get(), {c.x - nw / 2, c.y - top, c.x + nw / 2, c.y - foot}, needleA_,
                     D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
      rt->SetTransform(cur);
    }

  // ---- the frame: its shadow on the glass, the spokes, the rings over the spokes' ends
  {
    auto dark = brush(col(0, 0, 0, 0.42f)), soft = brush(col(0, 0, 0, 0.16f));
    for (int i = 0; i < 10; ++i) {
      const float a = 18.f + i * 36.f;
      rt->DrawLine(polar(cs, ringOut, a), polar(cs, rimIn, a), soft.Get(), sw + 3.f * u);
      rt->DrawLine(polar(cs, ringOut, a), polar(cs, rimIn, a), dark.Get(), sw);
    }
    const float rm = (rimIn + rimOut) / 2;
    rt->DrawEllipse(D2D1::Ellipse(cs, ri, ri), soft.Get(), iw + 3.f * u);
    rt->DrawEllipse(D2D1::Ellipse(cs, ri, ri), dark.Get(), iw);
    rt->DrawEllipse(D2D1::Ellipse(cs, rm, rm), soft.Get(), rimOut - rimIn + 3.f * u);
    rt->DrawEllipse(D2D1::Ellipse(cs, rm, rm), dark.Get(), rimOut - rimIn);
  }
  for (int i = 0; i < 10; ++i)
    brassSpoke(rt, c, ringOut - iw * 0.3f, rimIn + rw * 0.3f, 18.f + i * 36.f, sw / 2, 900000 + i);
  brassRing(rt, c, ringIn, ringOut, 1, 2);
  brassRing(rt, c, rimIn, rimOut, 0, 1);

  // ---- the chosen pane's frame catches its light
  for (int i = 0; i < 10; ++i) {
    const float l = lift(i);
    if (l <= 0.f) continue;
    const float a = i * 36.f, k = l * (1.f + 0.5f * (i == sel_ ? pulse : 0.f));
    if (auto edge = sector(c, ringOut, rimIn, a, 18.f, sw)) {  // the pane's edge, inside the brass
      rt->DrawGeometry(edge.Get(), brush(col(255, 214, 140, 0.18f * k)).Get(), 4.f * u);
      rt->DrawGeometry(edge.Get(), brush(col(255, 234, 182, std::min(1.f, 0.65f * k))).Get(), 1.f * u);
    }
  }

  // ---- in the panes: the HUD's numbers by the rim, the items, their counts
  const float iconBase = std::min(64.f * u, R * 0.30f);  // Gothic 3 item icons are 64 px at 768 lines
  for (int i = 0; i < 10; ++i) {
    const float v = entry(i);
    if (v <= 0.f) continue;
    const size_t si = static_cast<size_t>(i);
    const float a = i * 36.f, l = lift(i);
    const bool bound = m.slotBound[si];
    const D2D1_POINT_2F pn = polar(c, rimIn - R * 0.068f, a);
    const D2D1_COLOR_F numCol = bound ? mix(alpha(kHudNumber, 0.8f), col(255, 244, 214), l) : alpha(kHudNumber, 0.3f);
    text(rt, std::to_wstring(i + 1), {pn.x - R * 0.1f, pn.y - kSmall * u, pn.x + R * 0.1f, pn.y + kSmall * u},
         kSmall * u, false, alpha(numCol, v), false, true);
    const D2D1_POINT_2F pc = polar(c, R * 0.715f, a);
    const auto& icon = m.slotIcons[si];
    if (icon) {
      const float spring = i == sel_ ? selSpring : l;  // the chosen icon springs up, the last one settles
      const float is = iconBase * (1.f + 0.14f * spring + 0.12f * (i == sel_ ? pulse : 0.f));
      drawIcon(rt, icon, pc, is, (bound ? 0.86f + 0.14f * l : 0.32f) * v);
      if (const int n = m.slotAmounts[si]; n > 1)  // lower right, as the HUD shows stacks
        count(rt, n, {pc.x + is * 0.47f, pc.y + is * 0.36f}, kSmall * u * (1.f + 0.1f * l),
              alpha(kHudCount, (bound ? 1.f : 0.45f) * v));
    } else if (!m.slotNames[si].empty()) {  // without the game's icon: the name
      const float bw = R * 0.34f, bh = R * 0.22f;
      const D2D1_POINT_2F pt = polar(c, R * 0.70f, a);
      float nameH = 0;
      auto name = fitLayout(m.slotNames[si], bw, bh, kLabel * u, kMin * u, 2, false, nameH);
      if (name)
        rt->DrawTextLayout({pt.x - bw / 2, pt.y - nameH / 2}, name.Get(),
                           brush(alpha(bound ? mix(alpha(kText, 0.85f), kTextHi, l) : alpha(kTextDim, 0.45f), v)).Get());
    } else {  // empty: a faint socket
      rt->DrawEllipse(D2D1::Ellipse(pc, 6.f * u, 6.f * u), brush(alpha(metal_.spoke[kMetalD / 2], (bound ? 0.5f : 0.25f) * v)).Get(), u);
    }
  }

  // ---- centre text: slot, item name, how to use it; new text eases in
  const float rd = ringIn;
  {
    const float ta = sel_ >= 0 || prevSel_ >= 0 ? 0.3f + 0.7f * selP : 1.f;
    const float dy = 5.f * u * (1.f - selP);
    const float tw = rd * 1.5f;
    std::wstring name;
    D2D1_COLOR_F nameCol = kTextHi;
    bool bold = true;
    float size = kName;
    if (sel_ >= 0) {
      caps(rt, std::wstring(tr(lang, L"Slot ", L"Platz ", L"Slot ")) + std::to_wstring(sel_ + 1), {c.x, c.y - rd * 0.42f + dy},
           kCaps * u * 0.93f, alpha(kHudNumber, 0.9f * ta));
      name = m.slotNames[static_cast<size_t>(sel_)];
      if (!m.slotBound[static_cast<size_t>(sel_)]) {
        name = tr(lang, L"Adanos has no key for this slot", L"Adanos hat keine Taste für diesen Platz", L"Adanos nie ma klawisza dla tego slotu");
        nameCol = kTextDim, bold = false, size = kLabel;
      } else if (name.empty()) {
        name = tr(lang, L"Empty", L"Leer", L"Pusty");
        nameCol = kTextDim, bold = false, size = kBody;
      }
    } else {
      name = tr(lang, L"Choose a slot", L"Platz wählen", L"Wybierz slot");
      nameCol = kTextDim, bold = false, size = kBody;
    }
    float th = 0;
    auto l = fitLayout(name, tw, rd * 0.52f, size * u, kMin * u, 3, bold, th);
    if (l) {
      const D2D1_POINT_2F at{c.x - tw / 2, c.y - rd * 0.04f - th / 2 + dy};
      rt->DrawTextLayout({at.x + u, at.y + u}, l.Get(), brush(col(0, 0, 0, 0.75f * ta)).Get());
      rt->DrawTextLayout(at, l.Get(), brush(alpha(nameCol, ta)).Get());
    }
  }
  {
    std::wstring hint = tr(lang, L"Release to use", L"Loslassen zum Benutzen", L"Puść, aby użyć");
    float hs = kSmall * u, gd = 21.f * u, gp = 7.f * u;
    float tw = textWidth(hint, hs, false);
    const float gw = glyphWidth(m.wheelButton, gd);
    float total = gw + gp + tw;
    const float avail = rd * 1.4f;
    if (total > avail) {
      const float k = avail / total;
      hs *= k, gd *= k, gp *= k;
    }
    tw = textWidth(hint, hs, false);
    total = gw * (hs / (kSmall * u)) + gp + tw;
    const float x0 = c.x - total / 2, y = c.y + rd * 0.48f;
    const float gws = total - gp - tw;
    glyph(rt, m.wheelButton, m.style, {x0 + gws / 2, y}, gd, 1.f, false);
    text(rt, hint, {x0 + gws + gp - 4 * u, y - hs, x0 + total + 4 * u, y + hs}, hs, false, kTextDim, false, true);
  }

  // ---- the shortcuts, in the quick-slot bar's own capsule
  const std::vector<RowItem> items = rowItems(m, now);
  const int ni = static_cast<int>(items.size());
  if (ni == 0) return;
  float barH = 56.f * u * 0.95f;
  float ic = barH * 0.70f, gd = barH * 0.42f, gp = barH * 0.13f, sep = barH * 0.55f, pad = barH * 0.55f;
  float fs = kLabel * u;
  std::vector<float> widths(items.size());
  auto measure = [&] {
    float total = 0;
    for (int k = 0; k < ni; ++k) {
      widths[k] = glyphWidth(items[k].button, gd) + gp + (items[k].icon ? ic + gp : 0) +
                  textWidth(items[k].label, fs, false);
      total += widths[k] + (k ? sep : 0);
    }
    return total;
  };
  float total = measure();
  if (total + 2 * pad > w * 0.96f) {  // a small wheel in a big window: scale the row down to fit
    const float k = (w * 0.96f) / (total + 2 * pad);
    barH *= k, ic *= k, gd *= k, gp *= k, sep *= k, pad *= k, fs *= k;
    total = measure();
  }
  const float rowIn = animate_ && !closing_ ? easeOut((since(now, openT_) - kRowDelayMs) / kRowMs) : 1.f;
  const float y = std::min(c.y + rimOut + R * 0.07f + barH / 2, h - barH / 2 - 2) + 8.f * u * (1.f - rowIn);
  barCapsule(rt, m, {c.x - total / 2 - pad, y - barH / 2, c.x + total / 2 + pad, y + barH / 2}, rowIn);
  float x = c.x - total / 2;
  for (int k = 0; k < ni; ++k) {
    const RowItem& it = items[k];
    const float a = (it.bound && it.amount != 0 ? 1.f : 0.45f) * rowIn;  // none left: dimmed
    const float gw = glyphWidth(it.button, gd);
    glyph(rt, it.button, m.style, {x + gw / 2, y}, gd, a, it.lit);
    float tx = x + gw + gp;
    if (it.icon) {
      const float is = it.lit ? ic * 1.12f : ic;
      if (it.lit) glow(rt, {tx + ic / 2, y}, ic * 0.7f, col(250, 214, 140, 0.35f * rowIn));
      drawIcon(rt, it.icon, {tx + ic / 2, y}, is, a);
      if (it.amount >= 0)
        count(rt, it.amount, {tx + ic / 2 + is * 0.52f, y + is * 0.32f}, kSmall * u * 0.95f * (fs / (kLabel * u)),
              alpha(kHudCount, a));
      tx += ic + gp;
    }
    text(rt, it.label, {tx - 2, y - fs, x + widths[k] + 2, y + fs}, fs, false, alpha(it.lit ? kTextHi : kText, a),
         false, true);
    x += widths[k];
    if (k + 1 < ni) {  // a fine brass divider
      const float dx = x + sep / 2;
      rt->DrawLine({dx, y - barH * 0.22f}, {dx, y + barH * 0.22f}, brush(alpha(metal_.spoke[kMetalD / 2], 0.6f * rowIn)).Get(), u);
      x += sep;
    }
  }
}

// ---------------------------------------------------------------- test helpers

namespace {
ComPtr<ID2D1Bitmap> sceneBitmap(ID2D1RenderTarget* rt, const std::shared_ptr<const Image>& img) {
  ComPtr<ID2D1Bitmap> bmp;
  if (!img || img->w <= 0 || img->h <= 0) return bmp;
  rt->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(img->w), static_cast<UINT32>(img->h)), img->px.data(),
                   static_cast<UINT32>(img->w) * 4,
                   D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)), &bmp);
  return bmp;
}
}  // namespace

bool WheelRenderer::renderToPng(const OverlayModel& m, int gameW, int gameH, const std::shared_ptr<const Image>& scene,
                                const std::wstring& path, float atMs) {
  ComPtr<IWICImagingFactory> wic;
  ComPtr<IWICBitmap> out;
  ComPtr<ID2D1RenderTarget> rt;
  ComPtr<ID2D1DeviceContext> dc;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
      FAILED(wic->CreateBitmap(gameW, gameH, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &out)))
    return false;
  const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                                  D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
  if (FAILED(d2d_->CreateWicBitmapRenderTarget(out.Get(), props, &rt)) || FAILED(rt.As(&dc))) return false;
  dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  auto sceneBmp = sceneBitmap(dc.Get(), scene);
  const float W = static_cast<float>(gameW), H = static_cast<float>(gameH);
  dc->BeginDraw();
  // The game itself, sharp: what the blurred backdrop is made from (the overlay draws over it).
  if (sceneBmp) dc->DrawBitmap(sceneBmp.Get(), {0, 0, W, H}, 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
  ComPtr<ID2D1Bitmap1> layerBmp;  // the overlay's own frame, composited over the game like DWM does
  dc->CreateBitmap(D2D1::SizeU(gameW, gameH), nullptr, 0,
                   D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
                                           D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)),
                   &layerBmp);
  ComPtr<ID2D1Image> gameTarget;
  dc->GetTarget(&gameTarget);
  if (layerBmp) dc->SetTarget(layerBmp.Get());
  const unsigned long long t0 = GetTickCount64();
  opened_ = closing_ = false;
  if (atMs < 0) {
    animate_ = false;
    drawFrame(dc.Get(), m, W, H, sceneBmp.Get(), t0);
  } else {
    animate_ = true;
    for (float t = 0; t <= atMs; t += 16.f)  // run the animation up to atMs, frame by frame
      drawFrame(dc.Get(), m, W, H, sceneBmp.Get(), t0 + static_cast<unsigned long long>(t));
  }
  animate_ = true;
  opened_ = closing_ = false;
  if (layerBmp) {
    dc->SetTarget(gameTarget.Get());
    dc->DrawImage(layerBmp.Get());
  }
  const HRESULT end = dc->EndDraw();
  dropDeviceResources();
  if (FAILED(end)) return false;

  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapEncoder> enc;
  ComPtr<IWICBitmapFrameEncode> frame;
  return SUCCEEDED(wic->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
         SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
         SUCCEEDED(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache)) &&
         SUCCEEDED(enc->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
         SUCCEEDED(frame->WriteSource(out.Get(), nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(enc->Commit());
}

double WheelRenderer::timeFrames(const OverlayModel& m, int gameW, int gameH, const std::shared_ptr<const Image>& scene,
                                 int frames) {
  ComPtr<ID3D11Device> d3d;
  ComPtr<ID3D11DeviceContext> ctx;
  if (frames <= 0 || FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                              nullptr, 0, D3D11_SDK_VERSION, &d3d, nullptr, &ctx)))
    return -1;
  ComPtr<IDXGIDevice> dxgi;
  ComPtr<ID2D1Device> dev;
  ComPtr<ID2D1DeviceContext> dc;
  ComPtr<ID2D1Bitmap1> target;
  if (FAILED(d3d.As(&dxgi)) || FAILED(d2d_->CreateDevice(dxgi.Get(), &dev)) ||
      FAILED(dev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc)) ||
      FAILED(dc->CreateBitmap(D2D1::SizeU(gameW, gameH), nullptr, 0,
                              D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
                                                      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                                                        D2D1_ALPHA_MODE_PREMULTIPLIED)),
                              &target)))
    return -1;
  dc->SetTarget(target.Get());
  dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  auto sceneBmp = sceneBitmap(dc.Get(), scene);
  D3D11_QUERY_DESC qd{D3D11_QUERY_EVENT, 0};
  ComPtr<ID3D11Query> done;
  d3d->CreateQuery(&qd, &done);
  LARGE_INTEGER f, t0, t1;
  QueryPerformanceFrequency(&f);
  opened_ = closing_ = false;
  const unsigned long long start = GetTickCount64();
  QueryPerformanceCounter(&t0);
  for (int k = 0; k < frames; ++k) {  // the opening, then the open wheel: 60 frames a second
    dc->BeginDraw();
    drawFrame(dc.Get(), m, static_cast<float>(gameW), static_cast<float>(gameH), sceneBmp.Get(),
              start + static_cast<unsigned long long>(k) * 16);
    dc->EndDraw();
    if (done) {  // wait for the GPU, so the time includes its work
      ctx->End(done.Get());
      ctx->Flush();
      while (ctx->GetData(done.Get(), nullptr, 0, 0) == S_FALSE) YieldProcessor();
    }
  }
  QueryPerformanceCounter(&t1);
  opened_ = closing_ = false;
  dropDeviceResources();
  return 1000.0 * static_cast<double>(t1.QuadPart - t0.QuadPart) / static_cast<double>(f.QuadPart) / frames;
}

}  // namespace g3pad
