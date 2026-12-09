// End-to-end smoke test of G3PadLayer.dll without Adanos: this program plays the part of
// adanos.exe. It hands the layer an empty SDL jump table, as the SDL inside Adanos does, then
// uses SDL only through that table. A virtual Xbox pad stands in for the physical controller.
#include <SDL3/SDL.h>
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

enum DynIdx : unsigned {
#define SDL_DYNAPI_PROC(rc, fn, params, args, ret) IDX_##fn,
#include "SDL_dynapi_procs.h"
#undef SDL_DYNAPI_PROC
  IDX_COUNT
};

static void* g_table[IDX_COUNT];
#define CALL(fn) (reinterpret_cast<decltype(&fn)>(g_table[IDX_##fn]))

static int g_pass = 0, g_fail = 0;
#define CHECK(c)                                                    \
  do {                                                              \
    if (c) ++g_pass;                                                \
    else {                                                          \
      ++g_fail;                                                     \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);      \
    }                                                               \
  } while (0)

using DebugStateFn = int (*)(int*, int*, int*);
static DebugStateFn g_debugState;

struct Seen {
  int fakeEvents = 0;            // events about the hidden physical pad that reached the "game"
  bool down[SDL_GAMEPAD_BUTTON_COUNT] = {};
  bool mirrorAdded = false, mirrorRemoved = false;
  void clear() { *this = Seen{}; }
};
static Seen g_seen;
static SDL_JoystickID g_fake = 0, g_mirror = 0;

static void pump(int ms) {
  const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(ms);
  do {
    SDL_Event e;
    while (CALL(SDL_PollEvent)(&e)) {
      if (e.type < 0x600 || e.type >= 0x700) continue;
      if (e.jdevice.which == g_fake) ++g_seen.fakeEvents;
      if (e.type == SDL_EVENT_GAMEPAD_ADDED && e.gdevice.which != g_fake) g_mirror = e.gdevice.which, g_seen.mirrorAdded = true;
      if (e.type == SDL_EVENT_GAMEPAD_REMOVED && e.gdevice.which == g_mirror) g_seen.mirrorRemoved = true;
      if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.which == g_mirror && e.gbutton.button < SDL_GAMEPAD_BUTTON_COUNT)
        g_seen.down[e.gbutton.button] = true;
    }
    Sleep(4);
  } while (GetTickCount64() < end);
}

static int wheelMode() {
  int mode = -1, hl = -1, n = 0;
  g_debugState(&mode, &hl, &n);
  return mode;
}
static int wheelHighlight() {
  int mode = -1, hl = -1, n = 0;
  g_debugState(&mode, &hl, &n);
  return hl;
}
static int mirrorCount() {
  int mode = -1, hl = -1, n = 0;
  g_debugState(&mode, &hl, &n);
  return n;
}

static std::string readLog(const std::wstring& path) {
  std::string s;
  HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) return s;
  char buf[65536];
  DWORD n = 0;
  while (ReadFile(h, buf, sizeof buf, &n, nullptr) && n) s.append(buf, n);
  CloseHandle(h);
  return s;
}

// --exit-without-quit: end the way Adanos does, without SDL_Quit, so that the layer's objects meet
// process exit with their threads already stopped by Windows. The process must still exit cleanly.
int main(int argc, char** argv) {
  const bool noQuit = argc > 1 && std::strcmp(argv[1], "--exit-without-quit") == 0;
  wchar_t exe[MAX_PATH];
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  std::wstring dir(exe);
  dir = dir.substr(0, dir.find_last_of(L'\\'));
  const std::wstring logFile = dir + L"\\G3PadAdanos.log";
  DeleteFileW(logFile.c_str());
  SetEnvironmentVariableA("G3PAD_DRYRUN", "1");  // log keys, never type them

  HMODULE layer = LoadLibraryW((dir + L"\\G3PadLayer.dll").c_str());
  if (!layer) {
    std::printf("cannot load G3PadLayer.dll (%lu)\n", GetLastError());
    return 2;
  }
  using EntryFn = Sint32(SDLCALL*)(Uint32, void*, Uint32);
  auto entry = reinterpret_cast<EntryFn>(GetProcAddress(layer, "SDL_DYNAPI_entry"));
  g_debugState = reinterpret_cast<DebugStateFn>(GetProcAddress(layer, "G3Pad_DebugState"));
  CHECK(entry && g_debugState);
  if (!entry || !g_debugState) return 2;
  CHECK(entry(2, g_table, sizeof g_table) == 0);
  CHECK(entry(2, g_table, sizeof g_table + sizeof(void*)) < 0);  // a newer SDL is refused, not crashed

  // Only virtual pads, so a real controller on this PC does not change the result.
  for (const char* hint : {SDL_HINT_XINPUT_ENABLED, SDL_HINT_JOYSTICK_RAWINPUT, SDL_HINT_JOYSTICK_HIDAPI,
                           SDL_HINT_JOYSTICK_WGI, SDL_HINT_JOYSTICK_DIRECTINPUT, SDL_HINT_JOYSTICK_GAMEINPUT})
    CALL(SDL_SetHint)(hint, "0");
  // With a window (the --exit-without-quit part), SDL drops pad input while the window is not in
  // front, and Windows may not put a test's window in front.
  CALL(SDL_SetHint)(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  CHECK(CALL(SDL_Init)(SDL_INIT_GAMEPAD));

  // The "physical" controller: an Xbox One pad.
  SDL_VirtualJoystickDesc d;
  std::memset(&d, 0, sizeof d);
  d.version = sizeof d;
  d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  d.vendor_id = 0x045e;
  d.product_id = 0x02ea;
  d.nbuttons = 15;
  d.button_mask = (1u << 15) - 1;  // South .. DpadRight: index = SDL_GamepadButton
  d.naxes = 6;
  d.axis_mask = 0x3f;
  d.name = "Smoke test pad";
  g_fake = CALL(SDL_AttachVirtualJoystick)(&d);
  CHECK(g_fake != 0);
  SDL_Joystick* fake = CALL(SDL_OpenJoystick)(g_fake);
  CHECK(fake != nullptr);
  CALL(SDL_SetJoystickVirtualAxis)(fake, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
  CALL(SDL_SetJoystickVirtualAxis)(fake, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
  pump(150);

  std::printf("pads: fake %u, mirror %u, mirrors in layer %d\n", g_fake, g_mirror, mirrorCount());
  CHECK(mirrorCount() == 1);
  CHECK(g_seen.mirrorAdded);
  CHECK(g_seen.fakeEvents == 0);
  int n = 0;
  SDL_JoystickID* ids = CALL(SDL_GetGamepads)(&n);
  std::printf("GetGamepads: %d:", n);
  for (int i = 0; ids && i < n; ++i) std::printf(" %u", ids[i]);
  std::printf("\n");
  CHECK(n == 1 && ids && ids[0] == g_mirror && ids[0] != g_fake);
  CALL(SDL_free)(ids);
  CHECK(CALL(SDL_GetGamepadTypeForID)(g_mirror) == SDL_GAMEPAD_TYPE_XBOXONE);
  SDL_Gamepad* pad = CALL(SDL_OpenGamepad)(g_mirror);
  CHECK(pad != nullptr);
  if (!pad) return 1;

  // Pass-through.
  CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_SOUTH, true);
  CALL(SDL_SetJoystickVirtualAxis)(fake, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767);
  CALL(SDL_SetJoystickVirtualAxis)(fake, SDL_GAMEPAD_AXIS_LEFTX, 20000);
  pump(60);
  CHECK(CALL(SDL_GetGamepadButton)(pad, SDL_GAMEPAD_BUTTON_SOUTH));
  CHECK(CALL(SDL_GetGamepadAxis)(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 30000);
  CHECK(std::abs(CALL(SDL_GetGamepadAxis)(pad, SDL_GAMEPAD_AXIS_LEFTX) - 20000) < 2);
  CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_SOUTH, false);
  CALL(SDL_SetJoystickVirtualAxis)(fake, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
  CALL(SDL_SetJoystickVirtualAxis)(fake, SDL_GAMEPAD_AXIS_LEFTX, 0);
  pump(60);
  CHECK(!CALL(SDL_GetGamepadButton)(pad, SDL_GAMEPAD_BUTTON_SOUTH));
  CHECK(CALL(SDL_GetGamepadAxis)(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) < 100);

  // A short tap of the wheel button still reaches the game.
  g_seen.clear();
  CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
  pump(80);
  CHECK(!g_seen.down[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER]);
  CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false);
  pump(120);
  CHECK(g_seen.down[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER]);
  CHECK(!CALL(SDL_GetGamepadButton)(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER));

  // Hold: the wheel opens, the right stick picks slot 5, the camera rests, release uses it.
  g_seen.clear();
  CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
  pump(350);
  CHECK(wheelMode() == 2);  // Open
  const double a = 4 * 36.0 * 3.14159265358979323846 / 180.0;
  CALL(SDL_SetJoystickVirtualAxis)(fake, SDL_GAMEPAD_AXIS_RIGHTX, static_cast<Sint16>(std::lround(std::sin(a) * 32767)));
  CALL(SDL_SetJoystickVirtualAxis)(fake, SDL_GAMEPAD_AXIS_RIGHTY, static_cast<Sint16>(std::lround(-std::cos(a) * 32767)));
  pump(60);
  CHECK(wheelHighlight() == 4);
  CHECK(CALL(SDL_GetGamepadAxis)(pad, SDL_GAMEPAD_AXIS_RIGHTX) == 0);
  CHECK(CALL(SDL_GetGamepadAxis)(pad, SDL_GAMEPAD_AXIS_RIGHTY) == 0);
  CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false);
  pump(60);
  CHECK(wheelMode() == 0);  // Idle
  CHECK(CALL(SDL_GetGamepadAxis)(pad, SDL_GAMEPAD_AXIS_RIGHTX) == 0);  // still held: latched
  CALL(SDL_SetJoystickVirtualAxis)(fake, SDL_GAMEPAD_AXIS_RIGHTX, 0);
  CALL(SDL_SetJoystickVirtualAxis)(fake, SDL_GAMEPAD_AXIS_RIGHTY, 0);
  pump(60);
  CHECK(!g_seen.down[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER]);

  // Wheel button + X: health potion; neither button reaches the game.
  g_seen.clear();
  CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
  pump(40);
  CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_WEST, true);
  pump(40);
  CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false);
  pump(40);
  CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_WEST, false);
  pump(80);
  CHECK(!g_seen.down[SDL_GAMEPAD_BUTTON_WEST]);
  CHECK(!g_seen.down[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER]);
  CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_WEST, true);
  pump(40);
  CHECK(g_seen.down[SDL_GAMEPAD_BUTTON_WEST]);  // alone it is the game's again
  CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_WEST, false);
  pump(40);
  CHECK(g_seen.fakeEvents == 0);

  if (noQuit) {  // a game window with the wheel drawn over it (GPU, live blur), as in a real session
    CHECK(CALL(SDL_InitSubSystem)(SDL_INIT_VIDEO));
    SDL_Window* win = CALL(SDL_CreateWindow)("G3Pad smoke game", 800, 450, 0);
    CHECK(win != nullptr);
    pump(300);
    CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
    pump(900);
    CHECK(wheelMode() == 2);
    HWND ov = FindWindowW(L"G3PadAdanosWheelOverlay", nullptr);
    CHECK(ov && IsWindowVisible(ov));
    CALL(SDL_SetJoystickVirtualButton)(fake, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false);
    pump(600);
    CHECK(ov && !IsWindowVisible(ov));
  }

  // Unplugging the controller removes the mirror.
  CALL(SDL_CloseJoystick)(fake);
  CHECK(CALL(SDL_DetachVirtualJoystick)(g_fake));
  pump(150);
  CHECK(mirrorCount() == 0);
  CHECK(g_seen.mirrorRemoved);
  ids = CALL(SDL_GetGamepads)(&n);
  CHECK(n == 0);
  CALL(SDL_free)(ids);
  CALL(SDL_CloseGamepad)(pad);
  if (noQuit) {
    std::printf("%d passed, %d failed; leaving without SDL_Quit\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
  }
  CALL(SDL_Quit)();

  const std::string log = readLog(logFile);
  CHECK(log.find("Layer active") != std::string::npos);
  CHECK(log.find("Action quick slot 5 -> scan") != std::string::npos);
  CHECK(log.find("Action health potion -> scan") != std::string::npos);
  CHECK(log.find("Action quick slot 5 -> scan") == log.rfind("Action quick slot 5 -> scan"));  // exactly once
  CHECK(log.find("Wheel opened") != std::string::npos);
  std::printf("---- G3PadAdanos.log ----\n%s-------------------------\n", log.c_str());
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
