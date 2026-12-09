// Live check of the overlay on the real desktop, over a patterned test window standing in for Adanos:
// the wheel is drawn (GPU, DirectComposition), the game behind it is blurred (live capture) rather
// than only dimmed, clicks pass through to the game, and the overlay goes away when the wheel closes.
// Shows a window for about two seconds. Usage: g3pad_live [folder for screenshots and log]
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "common/log.h"
#include "overlay/overlay.h"

using namespace g3pad;

static int g_pass = 0, g_fail = 0;
#define CHECK(c)                                               \
  do {                                                         \
    if (c) ++g_pass;                                           \
    else {                                                     \
      ++g_fail;                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
    }                                                          \
  } while (0)

static LRESULT CALLBACK gameProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_PAINT) {  // fine coloured stripes: lots of detail for a blur to remove
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT r;
    GetClientRect(h, &r);
    for (int x = 0; x < r.right; x += 6) {
      const int k = (x / 6) % 3;
      HBRUSH b = CreateSolidBrush(k == 0 ? RGB(230, 200, 60) : k == 1 ? RGB(40, 90, 200) : RGB(250, 250, 250));
      RECT s{x, 0, x + 3, r.bottom};
      FillRect(dc, &s, b);
      DeleteObject(b);
    }
    EndPaint(h, &ps);
    return 0;
  }
  if (msg == WM_ERASEBKGND) {
    RECT r;
    GetClientRect(h, &r);
    FillRect(reinterpret_cast<HDC>(wp), &r, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    return 1;
  }
  return DefWindowProcW(h, msg, wp, lp);
}

static void pump(DWORD ms) {
  const ULONGLONG end = GetTickCount64() + ms;
  while (GetTickCount64() < end) {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    Sleep(5);
  }
}

struct Shot {
  int w = 0, h = 0;
  std::vector<unsigned> px;  // 0x00RRGGBB
  unsigned at(int x, int y) const { return px[static_cast<size_t>(y) * w + x]; }
};

static Shot grab(const RECT& r) {  // the composed desktop, as the player sees it
  Shot s;
  s.w = r.right - r.left;
  s.h = r.bottom - r.top;
  HDC screen = GetDC(nullptr);
  HDC mem = CreateCompatibleDC(screen);
  BITMAPINFO bi{};
  bi.bmiHeader.biSize = sizeof bi.bmiHeader;
  bi.bmiHeader.biWidth = s.w;
  bi.bmiHeader.biHeight = -s.h;
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  void* bits = nullptr;
  HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
  HGDIOBJ old = SelectObject(mem, bmp);
  BitBlt(mem, 0, 0, s.w, s.h, screen, r.left, r.top, SRCCOPY | CAPTUREBLT);
  s.px.assign(static_cast<unsigned*>(bits), static_cast<unsigned*>(bits) + static_cast<size_t>(s.w) * s.h);
  SelectObject(mem, old);
  DeleteObject(bmp);
  DeleteDC(mem);
  ReleaseDC(nullptr, screen);
  return s;
}

// Detail in a region: mean absolute difference between horizontal neighbours (all channels).
static double detail(const Shot& s, int x0, int y0, int x1, int y1) {
  double sum = 0;
  int n = 0;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x + 1 < x1; ++x, ++n) {
      const unsigned a = s.at(x, y), b = s.at(x + 1, y);
      for (int k = 0; k < 24; k += 8) sum += std::abs(static_cast<int>((a >> k) & 255) - static_cast<int>((b >> k) & 255));
    }
  return n ? sum / n : 0;
}

static void save(const Shot& s, const std::wstring& path) {  // 32-bit BMP, for a look by eye
  BITMAPFILEHEADER fh{};
  BITMAPINFOHEADER ih{};
  ih.biSize = sizeof ih;
  ih.biWidth = s.w;
  ih.biHeight = -s.h;
  ih.biPlanes = 1;
  ih.biBitCount = 32;
  const DWORD bytes = static_cast<DWORD>(s.px.size() * 4);
  fh.bfType = 0x4d42;
  fh.bfOffBits = sizeof fh + sizeof ih;
  fh.bfSize = fh.bfOffBits + bytes;
  HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return;
  DWORD n = 0;
  WriteFile(f, &fh, sizeof fh, &n, nullptr);
  WriteFile(f, &ih, sizeof ih, &n, nullptr);
  WriteFile(f, s.px.data(), bytes, &n, nullptr);
  CloseHandle(f);
}

static double difference(const Shot& a, const Shot& b, int x0, int y0, int x1, int y1) {
  double sum = 0;
  int n = 0;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x, ++n)
      for (int k = 0; k < 24; k += 8)
        sum += std::abs(static_cast<int>((a.at(x, y) >> k) & 255) - static_cast<int>((b.at(x, y) >> k) & 255));
  return n ? sum / n : 0;
}

int wmain(int argc, wchar_t** argv) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  const std::wstring out = argc > 1 ? argv[1] : L"";
  if (!out.empty()) logInit(out + L"\\live.log", true);

  WNDCLASSEXW wc{sizeof wc};
  wc.lpfnWndProc = gameProc;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.lpszClassName = L"G3PadLiveTestGame";
  RegisterClassExW(&wc);
  const RECT gr{60, 60, 60 + 960, 60 + 540};
  HWND game = CreateWindowExW(0, wc.lpszClassName, L"G3Pad live test (stand-in game)", WS_POPUP | WS_VISIBLE,
                              gr.left, gr.top, 960, 540, nullptr, nullptr, wc.hInstance, nullptr);
  SetForegroundWindow(game);
  pump(400);
  const Shot before = grab(gr);

  Overlay ov;
  ov.setGameWindow(game);
  ov.start(L"");
  pump(300);
  ov.update([](OverlayModel& m) {
    m.visible = true;
    m.highlight = 2;
    m.slotNames[2] = L"Hunting bow";
    m.slotBound.fill(true);
    m.potionNames[0] = L"Healing potion";
    m.potionNames[1] = L"Mana potion";
    m.potionNames[2] = L"Endurance potion";
    m.potionBound[0] = m.potionBound[1] = m.potionBound[2] = true;
    m.saveTime = L"15:51";
  });
  pump(700);
  const Shot open = grab(gr);
  HWND overlay = FindWindowW(L"G3PadAdanosWheelOverlay", nullptr);
  if (!out.empty()) save(open, out + L"\\live-open.bmp");
  // Windows marks a captured window with a yellow frame unless borderless capture is allowed:
  // the game's outermost pixels must not turn yellow.
  int yellow = 0;
  for (int x = 0; x < open.w; x += 4) {
    const unsigned p = open.at(x, 0);
    const int R = (p >> 16) & 255, G = (p >> 8) & 255, B = p & 255;
    if (R > 200 && G > 160 && B < 80) ++yellow;
  }
  std::printf("yellow pixels on the top edge: %d\n", yellow);
  CHECK(yellow < 5);

  // Away from the wheel (top-left corner): only the backdrop. In the middle: the wheel.
  const double d0 = detail(before, 10, 10, 130, 130), d1 = detail(open, 10, 10, 130, 130);
  const double wheel = difference(before, open, 380, 170, 580, 370);
  std::printf("detail in the corner: %.1f before, %.1f with the wheel (%.0f %%); wheel area changed by %.1f\n", d0, d1,
              d0 > 0 ? 100.0 * d1 / d0 : 0.0, wheel);
  CHECK(overlay && IsWindowVisible(overlay));
  CHECK(wheel > 30.0);         // the wheel is drawn
  CHECK(d1 < 0.12 * d0);       // blurred, not just dimmed (dimming alone keeps about half the detail)
  POINT mid{(gr.left + gr.right) / 2, (gr.top + gr.bottom) / 2};
  CHECK(WindowFromPoint(mid) == game);  // clicks reach the game

  ov.update([](OverlayModel& m) { m.visible = false; });
  pump(600);
  const Shot after = grab(gr);
  if (!out.empty()) {
    save(before, out + L"\\live-before.bmp");
    save(after, out + L"\\live-after.bmp");
  }
  const double back = difference(before, after, 0, 0, after.w, after.h);
  std::printf("after closing: difference to the game alone %.2f\n", back);
  CHECK(!IsWindowVisible(overlay));
  CHECK(back < 2.0);

  // Between uses the graphics device is released (and with it the Direct3D 11 driver's state); it is
  // rebuilt while the wheel button is held, before the wheel opens.
  const bool amdBefore = GetModuleHandleW(L"amdxx64.dll") != nullptr;
  CHECK(ov.deviceAlive());
  pump(Overlay::kIdleReleaseMs + 800);
  CHECK(!ov.deviceAlive());
  std::printf("AMD Direct3D 11 driver in the process: %s with the device, %s after the release\n",
              amdBefore ? "yes" : "no", GetModuleHandleW(L"amdxx64.dll") ? "yes" : "no");
  ov.prepare();
  pump(250);  // the hold time before the wheel opens
  const bool ready = ov.deviceAlive();
  ov.update([](OverlayModel& m) { m.visible = true; });
  const ULONGLONG t0 = GetTickCount64();
  while (!IsWindowVisible(overlay) && GetTickCount64() - t0 < 1000) pump(5);
  const ULONGLONG shownMs = GetTickCount64() - t0;
  std::printf("reopening: device ready after the hold %s, wheel on screen %llu ms after it opened\n",
              ready ? "yes" : "no", shownMs);
  CHECK(ready);
  CHECK(shownMs < 120);
  ov.update([](OverlayModel& m) { m.visible = false; });
  pump(600);
  CHECK(!IsWindowVisible(overlay));

  ov.stop();
  DestroyWindow(game);
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
