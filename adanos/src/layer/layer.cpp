// G3PadLayer.dll: loaded by the SDL inside adanos.exe through SDL3_DYNAMIC_API.
// Forwards every SDL call to an unmodified SDL3.dll and changes only what Adanos receives
// from controllers: each physical gamepad is replaced by a virtual one that mirrors it,
// minus what the quick-slot wheel needs.

#include <SDL3/SDL.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "audio/ui_sounds.h"
#include "common/ini.h"
#include "common/log.h"
#include "common/paths.h"
#include "logic/config.h"
#include "logic/gamedata.h"
#include "logic/keys.h"
#include "logic/wheel_logic.h"
#include "overlay/overlay.h"

namespace g3pad {

// One entry per SDL_DYNAPI_PROC line, in file order: the layout of SDL's jump table.
enum DynIdx : unsigned {
#define SDL_DYNAPI_PROC(rc, fn, params, args, ret) IDX_##fn,
#include "SDL_dynapi_procs.h"
#undef SDL_DYNAPI_PROC
  IDX_COUNT
};

void* g_real[IDX_COUNT];  // SDL3.dll's real functions
#define REAL(fn) (reinterpret_cast<decltype(&fn)>(::g3pad::g_real[::g3pad::IDX_##fn]))

namespace {

HMODULE g_self = nullptr;
std::wstring g_dir;
bool g_dryRun = false;
std::atomic<bool> g_servicesStarted{false};

// ------------------------------------------------------------------ configuration

WheelConfig g_wheelCfg;
AdanosKeys g_keys;
std::string g_languageOverride = "auto";
float g_wheelSize = 1.0f;
bool g_haptics = true;
bool g_soundsOn = true;
bool g_liveBlur = true;
std::wstring g_settingsPath;  // Adanos's Settings.ini
// Never destroyed: Adanos exits without SDL_Quit, and by the time this DLL is unloaded Windows has
// already stopped every thread, so releasing audio or graphics objects then can only go wrong.
UiSounds& g_sounds = *new UiSounds;
std::atomic<bool> g_soundsTried{false};

bool onOff(const Ini& ini, const char* section, const char* key, bool def) {
  const std::string v = lower(trim(ini.get(section, key, def ? "on" : "off")));
  return !(v == "0" || v == "off" || v == "no" || v == "false");
}
std::wstring g_adanosDir, g_gameDir;

std::vector<RowEntry> g_bar;  // the shortcut row under the wheel

void loadConfig() {
  Ini ini;
  bool have = ini.load(g_dir + L"\\G3PadAdanos.ini");
  std::vector<std::string> notes;
  const WheelSettings s = readWheelSettings(ini, notes);
  for (const auto& n : notes) logf("Config: %s", n.c_str());
  const WheelConfig& c = s.wheel;
  g_wheelCfg = c;
  g_bar = s.bar;
  g_languageOverride = ini.get("Overlay", "Language", "auto");
  g_wheelSize = static_cast<float>(std::clamp(ini.getDouble("Overlay", "Size", 1.0), 0.6, 1.3));
  g_haptics = onOff(ini, "Wheel", "Haptics", true);
  g_soundsOn = onOff(ini, "Wheel", "Sounds", true);
  g_liveBlur = onOff(ini, "Overlay", "Blur", true);
  g_dryRun = g_dryRun || ini.get("Debug", "DryRun", "0") == "1";
  logf("Config%s: wheel button %s, hold %.2f s, language %s, size %.2f, haptics %s, sounds %s, blur %s%s",
       have ? "" : " (defaults)", buttonName(c.wheelButton), c.holdTime,
       g_languageOverride.c_str(), g_wheelSize, g_haptics ? "on" : "off", g_soundsOn ? "on" : "off",
       g_liveBlur ? "on" : "off", g_dryRun ? ", DRY RUN (no keys sent)" : "");
}

// ------------------------------------------------------------------ key output

bool adanosInFront() {
  DWORD pid = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &pid);
  return pid == GetCurrentProcessId();
}

void sendScan(const KeyCode& k, bool up) {
  INPUT in{};
  in.type = INPUT_KEYBOARD;
  in.ki.wScan = k.scan;
  in.ki.dwFlags = KEYEVENTF_SCANCODE | (k.extended ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
  SendInput(1, &in, sizeof in);
}

void pressKey(const ActionEvent& a) {
  const KeyCode& k = g_keys.forAction(a);
  std::string what = describeAction(a);
  if (!k.valid) {
    logf("Action %s: Adanos has no keyboard key for it (Settings.ini: '%s')", what.c_str(), k.binding.c_str());
    return;
  }
  if (g_dryRun) {
    logf("Action %s -> scan 0x%02X%s (dry run)", what.c_str(), k.scan, k.extended ? " E0" : "");
    return;
  }
  if (!adanosInFront()) {
    logf("Action %s: not sent, Adanos is not the foreground window", what.c_str());
    return;
  }
  sendScan(k, false);
  KeyCode copy = k;
  std::thread([copy] {
    Sleep(60);
    sendScan(copy, true);
  }).detach();
  logf("Action %s -> scan 0x%02X%s", what.c_str(), k.scan, k.extended ? " E0" : "");
}

// ------------------------------------------------------------------ overlay and game data

Overlay& g_overlay = *new Overlay;  // never destroyed, as g_sounds
GameDataService& g_data = *new GameDataService;

PadStyle styleFor(SDL_GamepadType t) {
  switch (t) {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5: return PadStyle::PlayStation;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return PadStyle::Nintendo;
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE: return PadStyle::Xbox;
    default: return PadStyle::Generic;
  }
}

std::wstring readGamePath(const std::wstring& adanosDir) {
  std::string t;
  if (!readFileBytes(adanosDir + L"\\game-path.txt", t)) return {};
  size_t nl = t.find_first_of("\r\n");
  if (t.rfind("\xEF\xBB\xBF", 0) == 0) t = t.substr(3);
  return fromUtf8(trim(t.substr(0, nl)));
}

void startServices() {
  if (g_servicesStarted.exchange(true)) return;
  loadConfig();
  g_adanosDir = moduleDir(nullptr);
  g_gameDir = readGamePath(g_adanosDir);

  Ini settings;
  std::wstring settingsPath = documentsDir() + L"\\Adanos\\Settings.ini";
  g_settingsPath = settingsPath;
  g_sounds.setEnabled(g_soundsOn);
  g_sounds.setVolume(adanosEffectsVolume(settingsPath));
  g_overlay.setLiveBlur(g_liveBlur);
  if (settings.load(settingsPath)) {
    g_keys = loadAdanosKeys(settings);
    std::string slots;
    for (int i = 0; i < 10; ++i) {
      char buf[16];
      snprintf(buf, sizeof buf, "%s%d=%s%02X", i ? " " : "", i + 1, g_keys.slot[i].extended ? "E0 " : "",
               g_keys.slot[i].scan);
      slots += g_keys.slot[i].valid ? std::string(buf) : (i ? " " : "") + std::to_string(i + 1) + "=none";
    }
    logf("Adanos keys: quick slots %s; potions health %02X, mana %02X, stamina %02X", slots.c_str(),
         g_keys.health.scan, g_keys.mana.scan, g_keys.stamina.scan);
    if (lower(settings.get("Display", "display-mode")) == "exclusive") g_overlay.setDrawingAllowed(false);
  } else {
    logf("Adanos Settings.ini not found at %s: quick-slot keys unknown, using 1-0 and Numpad 7-9",
         toUtf8(settingsPath).c_str());
    for (int i = 0; i < 10; ++i) {
      char tok[8];
      snprintf(tok, sizeof tok, "k%x", i + 2);
      g_keys.slot[i] = parseKeyToken(tok);
    }
    g_keys.health = parseKeyToken("k47");
    g_keys.mana = parseKeyToken("k48");
    g_keys.stamina = parseKeyToken("k49");
  }

  g_overlay.update([&](OverlayModel& m) {
    for (int i = 0; i < 10; ++i) m.slotBound[static_cast<size_t>(i)] = g_keys.slot[i].valid;
    m.potionBound[0] = g_keys.health.valid;
    m.potionBound[1] = g_keys.mana.valid;
    m.potionBound[2] = g_keys.stamina.valid;
    m.bar = g_bar;
    m.wheelButton = g_wheelCfg.wheelButton;
    m.size = g_wheelSize;
  });
  g_overlay.start(g_gameDir.empty() ? std::wstring() : g_gameDir + L"\\Gothic3.ttf");

  GameDataService::Paths p;
  p.adanosDir = g_adanosDir;
  p.logFile = localAppDataDir() + L"\\Adanos\\Logs\\viewer.log";
  p.savesDir = documentsDir() + L"\\Adanos\\Saves";
  p.gameDirHint = g_gameDir;
  // Inside Adanos: the quick slots straight from the game's own inventory, read-only.
  g_data.enableLiveInventory(std::make_unique<ProcessMemory>(GetCurrentProcess()));
  g_data.start(p, g_languageOverride, [](const GameSnapshot& s) {
    if (g_soundsOn && !s.gameDir.empty() && !g_soundsTried.exchange(true)) g_sounds.load(s.gameDir);  // data thread
    g_overlay.update([&](OverlayModel& m) {
      m.slotNames = s.slotNames;
      m.slotIcons = s.slotIcons;
      m.slotAmounts = s.slotAmounts;
      m.slotEquipped = s.slotEquipped;
      m.live = s.live;
      for (int k = 0; k < 3; ++k) {
        m.potionNames[k] = s.potionNames[k];
        m.potionIcons[k] = s.potionIcons[k];
        m.potionAmounts[k] = s.potionAmounts[k];
      }
      m.art = s.art;
      m.fontFace = s.uiFont;
      m.saveTime = s.saveTime;
      m.lang = uiLanguage(s.language);
    });
    if (s.exclusiveFullscreen >= 0) g_overlay.setDrawingAllowed(s.exclusiveFullscreen == 0);
  });
  logf("Services started (Adanos %s, Gothic 3 %s)", toUtf8(g_adanosDir).c_str(),
       g_gameDir.empty() ? "unknown" : toUtf8(g_gameDir).c_str());
}

// ------------------------------------------------------------------ mirrored pads

struct Mirror {
  SDL_JoystickID phys = 0;
  SDL_Gamepad* physPad = nullptr;
  SDL_JoystickID virt = 0;
  SDL_Joystick* virtJoy = nullptr;  // our own handle, keeps the virtual pad updating
  SDL_GamepadType type = SDL_GAMEPAD_TYPE_UNKNOWN;
  std::string name;
  Uint32 buttonMask = 0, axisMask = 0;
  int bIdx[BtnCount] = {};
  int aIdx[AxisCount] = {};
  WheelLogic logic{g_wheelCfg};
  PadSnapshot sent;
  WheelView view;
  WheelMode mode = WheelMode::Idle;
  bool first = true;
  std::atomic<unsigned long long> updates{0};
  std::atomic<bool> gameRumble{false};  // Adanos has a rumble running on this pad
};

// A short, light pulse on the player's pad as wheel feedback. Skipped while Adanos rumbles the pad,
// so the wheel never cuts a game effect short.
void hapticTick(Mirror* m, Uint16 lo, Uint16 hi, Uint32 ms) {
  if (g_haptics && m->physPad && !m->gameRumble) REAL(SDL_RumbleGamepad)(m->physPad, lo, hi, ms);
}

std::mutex g_mx;                                 // guards the lists below
std::vector<std::unique_ptr<Mirror>> g_mirrors;  // touched on Adanos's thread only
std::vector<SDL_JoystickID> g_ours;              // virtual pads we created
std::vector<SDL_JoystickID> g_hidden;            // physical pads Adanos must not see
std::vector<SDL_JoystickID> g_pendingAdd, g_pendingRemove;

bool contains(const std::vector<SDL_JoystickID>& v, SDL_JoystickID id) {
  return std::find(v.begin(), v.end(), id) != v.end();
}
bool isOurs(SDL_JoystickID id) {
  std::lock_guard l(g_mx);
  return contains(g_ours, id);
}
bool isHidden(SDL_JoystickID id) {
  std::lock_guard l(g_mx);
  return contains(g_hidden, id);
}
void erase(std::vector<SDL_JoystickID>& v, SDL_JoystickID id) { v.erase(std::remove(v.begin(), v.end(), id), v.end()); }

Sint16 toVirtualTrigger(int16_t t) {  // 0..32767 -> -32768..32767
  int v = static_cast<int>(t) * 2 - 32768;
  return static_cast<Sint16>(std::clamp(v, -32768, 32767));
}

void SDLCALL mirrorUpdate(void* ud) {
  auto* m = static_cast<Mirror*>(ud);
  if (!m->physPad || !m->virtJoy) return;
  ++m->updates;
  PadSnapshot p;
  for (int b = 0; b < BtnCount; ++b)
    if (m->buttonMask & (1u << b)) p.b[static_cast<size_t>(b)] = REAL(SDL_GetGamepadButton)(m->physPad, static_cast<SDL_GamepadButton>(b));
  for (int a = 0; a < AxisCount; ++a)
    if (m->axisMask & (1u << a)) p.a[static_cast<size_t>(a)] = REAL(SDL_GetGamepadAxis)(m->physPad, static_cast<SDL_GamepadAxis>(a));
  const double now = static_cast<double>(REAL(SDL_GetTicksNS)()) / 1e9;
  StepOut o = m->logic.step(p, now);
  if (m->logic.mode() != m->mode) {
    const WheelMode was = m->mode;
    m->mode = m->logic.mode();
    if (m->mode == WheelMode::Pending) {  // the wheel may open: have everything ready when it does
      g_overlay.prepare();                // graphics and the picture of the game behind it
      g_data.poke();                      // the slots as they are this moment
    } else if (was == WheelMode::Pending && m->mode == WheelMode::Idle) {
      g_overlay.cancelPrepare();          // a tap: nothing to show
    }
  }

  for (int b = 0; b < BtnCount; ++b) {
    if (!(m->buttonMask & (1u << b))) continue;
    bool v = o.pad.b[static_cast<size_t>(b)];
    if (m->first || v != m->sent.b[static_cast<size_t>(b)]) REAL(SDL_SetJoystickVirtualButton)(m->virtJoy, m->bIdx[b], v);
  }
  for (int a = 0; a < AxisCount; ++a) {
    if (!(m->axisMask & (1u << a))) continue;
    int16_t v = o.pad.a[static_cast<size_t>(a)];
    if (m->first || v != m->sent.a[static_cast<size_t>(a)]) {
      Sint16 out = (a == LeftTrigger || a == RightTrigger) ? toVirtualTrigger(v) : v;
      REAL(SDL_SetJoystickVirtualAxis)(m->virtJoy, m->aIdx[a], out);
    }
  }
  m->sent = o.pad;
  m->first = false;

  bool usedSlot = false;
  for (const auto& act : o.actions) {
    pressKey(act);
    const bool sent = g_keys.forAction(act).valid;
    g_sounds.play(sent ? UiSound::Use : UiSound::Deny);
    if (sent) hapticTick(m, 0x2400, 0x3800, 32);
    if (act.act == Act::UseSlot) usedSlot = true;
    if (!sent) continue;
    const int flash = actionCode(act);
    g_overlay.update([&](OverlayModel& om) {
      om.flash = flash;
      om.flashTick = GetTickCount64();
    });
  }
  if (!(o.view == m->view)) {
    if (o.view.visible != m->view.visible) logf("Wheel %s", o.view.visible ? "opened" : "closed");
    if (o.view.visible && !m->view.visible) {
      g_sounds.setVolume(adanosEffectsVolume(g_settingsPath));  // follows Adanos's volume sliders
      g_sounds.play(UiSound::Open);
      hapticTick(m, 0x0c00, 0x1800, 16);
    } else if (o.view.visible && o.view.highlight != m->view.highlight && o.view.highlight >= 0) {
      g_sounds.play(UiSound::Select);
      hapticTick(m, 0x1000, 0x2000, 18);
    } else if (!o.view.visible && m->view.visible && !usedSlot) {
      g_sounds.play(UiSound::Close);
    }
    m->view = o.view;
    PadStyle style = styleFor(m->type);
    g_overlay.update([&](OverlayModel& om) {
      om.visible = o.view.visible;
      om.highlight = o.view.highlight;
      om.pointer = o.view.pointer;
      om.style = style;
    });
  }
}

bool SDLCALL mirrorRumble(void* ud, Uint16 lo, Uint16 hi) {
  auto* m = static_cast<Mirror*>(ud);
  m->gameRumble = lo != 0 || hi != 0;
  return m->physPad && REAL(SDL_RumbleGamepad)(m->physPad, lo, hi, 0xFFFF);
}
bool SDLCALL mirrorRumbleTriggers(void* ud, Uint16 l, Uint16 r) {
  auto* m = static_cast<Mirror*>(ud);
  return m->physPad && REAL(SDL_RumbleGamepadTriggers)(m->physPad, l, r, 0xFFFF);
}
bool SDLCALL mirrorSetLED(void* ud, Uint8 r, Uint8 g, Uint8 b) {
  auto* m = static_cast<Mirror*>(ud);
  return m->physPad && REAL(SDL_SetGamepadLED)(m->physPad, r, g, b);
}
bool SDLCALL mirrorSendEffect(void* ud, const void* data, int size) {
  auto* m = static_cast<Mirror*>(ud);
  return m->physPad && REAL(SDL_SendGamepadEffect)(m->physPad, data, size);
}
// No SetPlayerIndex forwarding: SDL keeps player numbers unique, so handing the mirror's number to
// the physical pad takes it from the mirror, which SDL reports back, which hands it on again: an
// endless loop (found by tests/smoke.cpp). The physical pad keeps its own number and LED.

void canonicalIds(SDL_GamepadType t, Uint16& vid, Uint16& pid) {
  switch (t) {
    case SDL_GAMEPAD_TYPE_XBOX360: vid = 0x045e; pid = 0x028e; break;
    case SDL_GAMEPAD_TYPE_XBOXONE: vid = 0x045e; pid = 0x02ea; break;
    case SDL_GAMEPAD_TYPE_PS3: vid = 0x054c; pid = 0x0268; break;
    case SDL_GAMEPAD_TYPE_PS4: vid = 0x054c; pid = 0x09cc; break;
    case SDL_GAMEPAD_TYPE_PS5: vid = 0x054c; pid = 0x0ce6; break;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: vid = 0x057e; pid = 0x2009; break;
    default: break;  // keep the physical IDs
  }
}

// Adanos's thread only, outside SDL's locks.
bool attachMirror(SDL_JoystickID phys) {
  {
    std::lock_guard l(g_mx);
    for (const auto& m : g_mirrors)
      if (m->phys == phys) return true;
  }
  auto m = std::make_unique<Mirror>();
  m->phys = phys;
  m->physPad = REAL(SDL_OpenGamepad)(phys);
  if (!m->physPad) {
    logf("Pad %u: cannot open (%s); left to Adanos", phys, REAL(SDL_GetError)());
    return false;
  }
  m->type = REAL(SDL_GetGamepadType)(m->physPad);
  const char* nm = REAL(SDL_GetGamepadName)(m->physPad);
  m->name = nm ? nm : "Gamepad";
  Uint16 vid = REAL(SDL_GetGamepadVendor)(m->physPad), pid = REAL(SDL_GetGamepadProduct)(m->physPad);
  const Uint16 physVid = vid, physPid = pid;
  canonicalIds(m->type, vid, pid);
  int nb = 0, na = 0;
  for (int b = 0; b < BtnCount; ++b)
    if (REAL(SDL_GamepadHasButton)(m->physPad, static_cast<SDL_GamepadButton>(b))) {
      m->buttonMask |= 1u << b;
      m->bIdx[b] = nb++;
    }
  for (int a = 0; a < AxisCount; ++a)
    if (REAL(SDL_GamepadHasAxis)(m->physPad, static_cast<SDL_GamepadAxis>(a))) {
      m->axisMask |= 1u << a;
      m->aIdx[a] = na++;
    }

  SDL_VirtualJoystickDesc d;
  std::memset(&d, 0, sizeof d);
  d.version = sizeof d;
  d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  d.vendor_id = vid;
  d.product_id = pid;
  d.nbuttons = static_cast<Uint16>(nb);
  d.naxes = static_cast<Uint16>(na);
  d.button_mask = m->buttonMask;
  d.axis_mask = m->axisMask;
  d.name = m->name.c_str();
  d.userdata = m.get();
  d.Update = mirrorUpdate;
  d.Rumble = mirrorRumble;
  d.RumbleTriggers = mirrorRumbleTriggers;
  d.SetLED = mirrorSetLED;
  d.SendEffect = mirrorSendEffect;

  {
    std::lock_guard l(g_mx);
    if (!contains(g_hidden, phys)) g_hidden.push_back(phys);
  }
  m->virt = REAL(SDL_AttachVirtualJoystick)(&d);
  if (!m->virt) {
    logf("Pad %u: cannot create the mirror (%s); left to Adanos", phys, REAL(SDL_GetError)());
    REAL(SDL_CloseGamepad)(m->physPad);
    std::lock_guard l(g_mx);
    erase(g_hidden, phys);
    return false;
  }
  {
    std::lock_guard l(g_mx);
    g_ours.push_back(m->virt);
  }
  m->virtJoy = REAL(SDL_OpenJoystick)(m->virt);
  if (m->virtJoy) {  // triggers rest at the bottom of the virtual axis range
    if (m->axisMask & (1u << LeftTrigger)) REAL(SDL_SetJoystickVirtualAxis)(m->virtJoy, m->aIdx[LeftTrigger], -32768);
    if (m->axisMask & (1u << RightTrigger)) REAL(SDL_SetJoystickVirtualAxis)(m->virtJoy, m->aIdx[RightTrigger], -32768);
  }
  logf("Pad %u: %s, type %s, %04x:%04x -> mirror %u as %04x:%04x, %d buttons, %d axes", phys, m->name.c_str(),
       REAL(SDL_GetGamepadStringForType)(m->type), physVid, physPid, m->virt, vid, pid, nb, na);
  std::lock_guard l(g_mx);
  g_mirrors.push_back(std::move(m));
  return true;
}

void detachMirror(SDL_JoystickID phys) {
  std::unique_ptr<Mirror> m;
  {
    std::lock_guard l(g_mx);
    auto it = std::find_if(g_mirrors.begin(), g_mirrors.end(), [&](const auto& x) { return x->phys == phys; });
    erase(g_hidden, phys);
    if (it == g_mirrors.end()) return;
    m = std::move(*it);
    g_mirrors.erase(it);
  }
  if (m->view.visible) g_overlay.update([](OverlayModel& om) { om.visible = false; });
  if (m->virtJoy) REAL(SDL_CloseJoystick)(m->virtJoy);
  REAL(SDL_DetachVirtualJoystick)(m->virt);
  {
    std::lock_guard l(g_mx);
    erase(g_ours, m->virt);
  }
  if (m->physPad) REAL(SDL_CloseGamepad)(m->physPad);
  logf("Pad %u: removed (mirror %u, %llu updates)", phys, m->virt, m->updates.load());
}

void detachAll() {
  std::vector<SDL_JoystickID> phys;
  {
    std::lock_guard l(g_mx);
    for (const auto& m : g_mirrors) phys.push_back(m->phys);
  }
  for (auto id : phys) detachMirror(id);
}

// Pending device changes seen in event filters/watches, handled on Adanos's thread.
void processPending() {
  std::vector<SDL_JoystickID> add, rem;
  {
    std::lock_guard l(g_mx);
    add.swap(g_pendingAdd);
    rem.swap(g_pendingRemove);
  }
  for (auto id : rem) detachMirror(id);
  for (auto id : add) {
    if (REAL(SDL_IsGamepad)(id) && attachMirror(id)) continue;
    std::lock_guard l(g_mx);
    erase(g_hidden, id);
  }
}

// ------------------------------------------------------------------ event filtering

enum class Ctx { App, Deferred };

bool isPadEvent(Uint32 t) { return t >= 0x600 && t < 0x700; }

// true: Adanos may see the event.
bool keepEvent(const SDL_Event* e, Ctx ctx) {
  const Uint32 t = e->type;
  if (!isPadEvent(t) || !g_servicesStarted) return true;
  const SDL_JoystickID id = e->jdevice.which;
  if (isOurs(id)) return true;
  if (t == SDL_EVENT_JOYSTICK_ADDED || t == SDL_EVENT_GAMEPAD_ADDED) {
    if (isHidden(id)) return false;
    if (ctx == Ctx::App) return !(REAL(SDL_IsGamepad)(id) && attachMirror(id));
    std::lock_guard l(g_mx);
    if (!contains(g_hidden, id)) {
      g_hidden.push_back(id);
      g_pendingAdd.push_back(id);
    }
    return false;
  }
  if (t == SDL_EVENT_JOYSTICK_REMOVED || t == SDL_EVENT_GAMEPAD_REMOVED) {
    if (!isHidden(id)) return true;
    if (ctx == Ctx::App) detachMirror(id);
    else {
      std::lock_guard l(g_mx);
      g_pendingRemove.push_back(id);
    }
    return false;
  }
  return !isHidden(id);
}

bool SDLCALL purgeFilter(void*, SDL_Event* e) { return keepEvent(e, Ctx::Deferred); }
void purgeHidden() { REAL(SDL_FilterEvents)(purgeFilter, nullptr); }

// ------------------------------------------------------------------ diagnostics

struct Counters {
  std::atomic<unsigned long long> poll{0}, peep{0}, wait{0}, waitTimeout{0}, watchAdd{0}, filterSet{0},
      getGamepads{0}, openGamepad{0}, openOurs{0};
} g_count;
unsigned long long g_startTick = 0;
bool g_diagDone = false;

void appTick() {
  processPending();
  if (!g_diagDone && g_startTick && GetTickCount64() - g_startTick > 30000) {
    g_diagDone = true;
    unsigned long long upd = 0;
    {
      std::lock_guard l(g_mx);
      for (const auto& m : g_mirrors) upd += m->updates;
    }
    logf("Diagnostics after 30 s: PollEvent %llu, PeepEvents %llu, WaitEvent %llu, WaitEventTimeout %llu, "
         "AddEventWatch %llu, SetEventFilter %llu, GetGamepads %llu, OpenGamepad %llu (of our mirrors %llu), "
         "mirror updates %llu",
         g_count.poll.load(), g_count.peep.load(), g_count.wait.load(), g_count.waitTimeout.load(),
         g_count.watchAdd.load(), g_count.filterSet.load(), g_count.getGamepads.load(), g_count.openGamepad.load(),
         g_count.openOurs.load(), upd);
  }
}

// ------------------------------------------------------------------ hooks (called by Adanos only)

void onPadSubsystem() {
  startServices();
  if (!g_startTick) g_startTick = GetTickCount64();
  int n = 0;
  SDL_JoystickID* ids = REAL(SDL_GetGamepads)(&n);
  for (int i = 0; ids && i < n; ++i)
    if (!isOurs(ids[i])) attachMirror(ids[i]);
  REAL(SDL_free)(ids);
}

bool SDLCALL Hook_Init(SDL_InitFlags flags) {
  bool ok = REAL(SDL_Init)(flags);
  if (ok && (flags & (SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK))) onPadSubsystem();
  return ok;
}
bool SDLCALL Hook_InitSubSystem(SDL_InitFlags flags) {
  bool ok = REAL(SDL_InitSubSystem)(flags);
  if (ok && (flags & (SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK))) onPadSubsystem();
  return ok;
}
void SDLCALL Hook_QuitSubSystem(SDL_InitFlags flags) {
  if (flags & (SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK)) detachAll();
  REAL(SDL_QuitSubSystem)(flags);
}
void SDLCALL Hook_Quit(void) {
  logf("SDL_Quit: removing mirrors");
  detachAll();
  g_data.stop();
  g_overlay.stop();
  g_sounds.close();
  REAL(SDL_Quit)();
}

bool SDLCALL Hook_PollEvent(SDL_Event* ev) {
  ++g_count.poll;
  appTick();
  if (!ev) {
    REAL(SDL_PumpEvents)();
    purgeHidden();
    return REAL(SDL_HasEvents)(SDL_EVENT_FIRST, SDL_EVENT_LAST);
  }
  for (;;) {
    if (!REAL(SDL_PollEvent)(ev)) return false;
    if (keepEvent(ev, Ctx::App)) return true;
  }
}

int SDLCALL Hook_PeepEvents(SDL_Event* events, int n, SDL_EventAction action, Uint32 minType, Uint32 maxType) {
  ++g_count.peep;
  if (action != SDL_ADDEVENT && minType < 0x700 && maxType >= 0x600) {
    appTick();
    purgeHidden();
  }
  return REAL(SDL_PeepEvents)(events, n, action, minType, maxType);
}

bool SDLCALL Hook_WaitEvent(SDL_Event* ev) {
  ++g_count.wait;
  appTick();
  for (;;) {
    if (!REAL(SDL_WaitEvent)(ev)) return false;
    if (!ev || keepEvent(ev, Ctx::App)) return true;
  }
}

bool SDLCALL Hook_WaitEventTimeout(SDL_Event* ev, Sint32 ms) {
  ++g_count.waitTimeout;
  appTick();
  const Uint64 end = REAL(SDL_GetTicks)() + static_cast<Uint64>(ms < 0 ? 0 : ms);
  for (;;) {
    Sint32 left = ms;
    if (ms > 0) {
      Uint64 now = REAL(SDL_GetTicks)();
      left = now >= end ? 0 : static_cast<Sint32>(end - now);
    }
    if (!REAL(SDL_WaitEventTimeout)(ev, left)) return false;
    if (!ev || keepEvent(ev, Ctx::App)) return true;
    if (ms >= 0 && REAL(SDL_GetTicks)() >= end) return false;
  }
}

struct AppFilter {
  SDL_EventFilter fn = nullptr;
  void* ud = nullptr;
};
AppFilter g_appFilter;
std::mutex g_watchMx;
std::vector<std::unique_ptr<AppFilter>> g_watches;

bool SDLCALL filterTrampoline(void* ud, SDL_Event* e) {
  auto* f = static_cast<AppFilter*>(ud);
  if (!keepEvent(e, Ctx::Deferred)) return true;  // hidden: Adanos's filter never sees it; we drop it later
  return f->fn ? f->fn(f->ud, e) : true;
}

void SDLCALL Hook_SetEventFilter(SDL_EventFilter fn, void* ud) {
  ++g_count.filterSet;
  g_appFilter.fn = fn;
  g_appFilter.ud = ud;
  REAL(SDL_SetEventFilter)(fn ? filterTrampoline : nullptr, fn ? &g_appFilter : nullptr);
}
bool SDLCALL Hook_GetEventFilter(SDL_EventFilter* fn, void** ud) {
  if (!g_appFilter.fn) return false;
  if (fn) *fn = g_appFilter.fn;
  if (ud) *ud = g_appFilter.ud;
  return true;
}
bool SDLCALL Hook_AddEventWatch(SDL_EventFilter fn, void* ud) {
  ++g_count.watchAdd;
  auto f = std::make_unique<AppFilter>();
  f->fn = fn;
  f->ud = ud;
  if (!REAL(SDL_AddEventWatch)(filterTrampoline, f.get())) return false;
  std::lock_guard l(g_watchMx);
  g_watches.push_back(std::move(f));
  return true;
}
void SDLCALL Hook_RemoveEventWatch(SDL_EventFilter fn, void* ud) {
  std::lock_guard l(g_watchMx);
  for (auto it = g_watches.begin(); it != g_watches.end(); ++it) {
    if ((*it)->fn == fn && (*it)->ud == ud) {
      REAL(SDL_RemoveEventWatch)(filterTrampoline, it->get());
      g_watches.erase(it);
      return;
    }
  }
}

SDL_JoystickID* filterIds(SDL_JoystickID* ids, int* count, int n) {
  if (!ids) {
    if (count) *count = 0;
    return ids;
  }
  int k = 0;
  for (int i = 0; i < n; ++i) {
    SDL_JoystickID id = ids[i];
    if (!isOurs(id) && !isHidden(id) && g_servicesStarted && REAL(SDL_IsGamepad)(id)) attachMirror(id);
    if (!isHidden(id)) ids[k++] = id;
  }
  ids[k] = 0;
  if (count) *count = k;
  return ids;
}
SDL_JoystickID* SDLCALL Hook_GetGamepads(int* count) {
  ++g_count.getGamepads;
  int n = 0;
  SDL_JoystickID* ids = REAL(SDL_GetGamepads)(&n);  // separate statement: n must be read after the call
  return filterIds(ids, count, n);
}
SDL_JoystickID* SDLCALL Hook_GetJoysticks(int* count) {
  int n = 0;
  SDL_JoystickID* ids = REAL(SDL_GetJoysticks)(&n);
  return filterIds(ids, count, n);
}
SDL_Gamepad* SDLCALL Hook_OpenGamepad(SDL_JoystickID id) {
  ++g_count.openGamepad;
  if (isOurs(id)) {
    ++g_count.openOurs;
    logf("Adanos opened mirror %u", id);
  } else if (isHidden(id)) {
    logf("Adanos opened hidden pad %u directly", id);
  }
  return REAL(SDL_OpenGamepad)(id);
}

void noteWindow(SDL_Window* w) {
  if (!w) return;
  auto h = static_cast<HWND>(REAL(SDL_GetPointerProperty)(REAL(SDL_GetWindowProperties)(w),
                                                           SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
  if (h) {
    g_overlay.setGameWindow(h);
    logf("Game window %p", static_cast<void*>(h));
  }
}
SDL_Window* SDLCALL Hook_CreateWindow(const char* title, int w, int h, SDL_WindowFlags flags) {
  SDL_Window* win = REAL(SDL_CreateWindow)(title, w, h, flags);
  noteWindow(win);
  return win;
}
SDL_Window* SDLCALL Hook_CreateWindowWithProperties(SDL_PropertiesID props) {
  SDL_Window* win = REAL(SDL_CreateWindowWithProperties)(props);
  noteWindow(win);
  return win;
}

void installHooks(void** t, size_t n) {
  auto set = [&](unsigned idx, void* fn) {
    if (idx < n) t[idx] = fn;
  };
  set(IDX_SDL_Init, reinterpret_cast<void*>(&Hook_Init));
  set(IDX_SDL_InitSubSystem, reinterpret_cast<void*>(&Hook_InitSubSystem));
  set(IDX_SDL_QuitSubSystem, reinterpret_cast<void*>(&Hook_QuitSubSystem));
  set(IDX_SDL_Quit, reinterpret_cast<void*>(&Hook_Quit));
  set(IDX_SDL_PollEvent, reinterpret_cast<void*>(&Hook_PollEvent));
  set(IDX_SDL_PeepEvents, reinterpret_cast<void*>(&Hook_PeepEvents));
  set(IDX_SDL_WaitEvent, reinterpret_cast<void*>(&Hook_WaitEvent));
  set(IDX_SDL_WaitEventTimeout, reinterpret_cast<void*>(&Hook_WaitEventTimeout));
  set(IDX_SDL_SetEventFilter, reinterpret_cast<void*>(&Hook_SetEventFilter));
  set(IDX_SDL_GetEventFilter, reinterpret_cast<void*>(&Hook_GetEventFilter));
  set(IDX_SDL_AddEventWatch, reinterpret_cast<void*>(&Hook_AddEventWatch));
  set(IDX_SDL_RemoveEventWatch, reinterpret_cast<void*>(&Hook_RemoveEventWatch));
  set(IDX_SDL_GetGamepads, reinterpret_cast<void*>(&Hook_GetGamepads));
  set(IDX_SDL_GetJoysticks, reinterpret_cast<void*>(&Hook_GetJoysticks));
  set(IDX_SDL_OpenGamepad, reinterpret_cast<void*>(&Hook_OpenGamepad));
  set(IDX_SDL_CreateWindow, reinterpret_cast<void*>(&Hook_CreateWindow));
  set(IDX_SDL_CreateWindowWithProperties, reinterpret_cast<void*>(&Hook_CreateWindowWithProperties));
}

}  // namespace
}  // namespace g3pad

using namespace g3pad;

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    g_self = module;
    DisableThreadLibraryCalls(module);
  }
  return TRUE;
}

// Called by the SDL inside Adanos (SDL_dynapi.c) to fill its jump table. Runs under SDL's
// dynapi spinlock before any other SDL call: no SDL use here except through SDL3.dll's entry.
extern "C" __declspec(dllexport) Sint32 SDLCALL SDL_DYNAPI_entry(Uint32 apiver, void* table, Uint32 tablesize) {
  g_dir = moduleDir(g_self);
  logInit(g_dir + L"\\G3PadAdanos.log", false);
  char host[MAX_PATH] = {};
  GetModuleFileNameA(nullptr, host, MAX_PATH);
  logf("G3PadLayer %s (SDL %s) loaded into %s; SDL dynapi version %u, table %u entries (ours %u)", G3PAD_VERSION,
       G3PAD_SDL_VERSION, host, apiver, static_cast<unsigned>(tablesize / sizeof(void*)), static_cast<unsigned>(IDX_COUNT));
  char dry[8] = {};
  g_dryRun = GetEnvironmentVariableA("G3PAD_DRYRUN", dry, sizeof dry) && dry[0] == '1';

  HMODULE sdl = LoadLibraryExW((g_dir + L"\\SDL3.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  auto realEntry = sdl ? reinterpret_cast<decltype(&SDL_DYNAPI_entry)>(GetProcAddress(sdl, "SDL_DYNAPI_entry")) : nullptr;
  if (!realEntry) {
    logf("Cannot load SDL3.dll beside the layer (error %lu)", GetLastError());
    return -1;
  }
  if (realEntry(apiver, g_real, sizeof g_real) < 0) {
    logf("SDL3.dll refused dynapi version %u", apiver);
    return -1;
  }
  if (realEntry(apiver, table, tablesize) < 0) {
    logf("SDL3.dll cannot serve this program's SDL (table of %u entries); Adanos needs a newer layer",
         static_cast<unsigned>(tablesize / sizeof(void*)));
    return -1;
  }
  installHooks(static_cast<void**>(table), tablesize / sizeof(void*));
  SetEnvironmentVariableA("SDL3_DYNAMIC_API", nullptr);  // not for child processes or SDL3.dll itself
  logf("Layer active");
  return 0;
}

// For the smoke test: the wheel state of the first mirror.
extern "C" __declspec(dllexport) int G3Pad_DebugState(int* mode, int* highlight, int* mirrors) {
  std::lock_guard l(g_mx);
  if (mirrors) *mirrors = static_cast<int>(g_mirrors.size());
  if (g_mirrors.empty()) return 0;
  if (mode) *mode = static_cast<int>(g_mirrors[0]->logic.mode());
  if (highlight) *highlight = g_mirrors[0]->logic.highlight();
  return 1;
}
