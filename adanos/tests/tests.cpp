// Unit tests for the wheel logic, key parsing and game data, plus overlay previews.
// Usage: g3pad_tests [output folder for previews]
#include <windows.h>

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

#include "audio/ui_sounds.h"
#include "common/ini.h"
#include "common/log.h"
#include "common/paths.h"
#include "logic/config.h"
#include "logic/gamedata.h"
#include "logic/keys.h"
#include "logic/live_slots.h"
#include "logic/wheel_logic.h"
#include "json.hpp"
#include "overlay/wheel_renderer.h"

using namespace g3pad;

static int g_pass = 0, g_fail = 0;
#define CHECK(c)                                                    \
  do {                                                              \
    if (c) ++g_pass;                                                \
    else {                                                          \
      ++g_fail;                                                     \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);      \
    }                                                               \
  } while (0)

static void stickTo(PadSnapshot& p, int ax, int ay, double deg, double mag = 1.0) {
  const double a = deg * 3.14159265358979323846 / 180.0;
  p.a[ax] = static_cast<int16_t>(std::lround(std::sin(a) * 32767 * mag));
  p.a[ay] = static_cast<int16_t>(std::lround(-std::cos(a) * 32767 * mag));
}

static void testSectors() {
  for (int i = 0; i < 10; ++i) {
    PadSnapshot p;
    stickTo(p, RightX, RightY, i * 36.0);
    CHECK(sectorFromStick(p.a[RightX], p.a[RightY], 0.5) == i);
    stickTo(p, RightX, RightY, i * 36.0 + 15.0);
    CHECK(sectorFromStick(p.a[RightX], p.a[RightY], 0.5) == i);
  }
  CHECK(sectorFromStick(8000, 8000, 0.5) == -1);
}

// A thumb resting on the line between two slots keeps the one it had: the next takes over only a few
// degrees past the edge (no flicker of clicks and ticks), on either stick and across slot 1 / slot 10.
static void testSectorHysteresis() {
  WheelLogic w;
  PadSnapshot p;
  p.b[LeftShoulder] = true;
  w.step(p, 0.0);
  w.step(p, 0.3);
  auto at = [&](double deg, double t) {
    stickTo(p, RightX, RightY, deg);
    return w.step(p, t).view.highlight;
  };
  CHECK(at(0.0, 0.31) == 0);
  CHECK(at(20.0, 0.32) == 0);   // past the edge at 18 degrees, within the margin
  CHECK(at(23.0, 0.33) == 0);
  CHECK(at(25.0, 0.34) == 1);   // clearly in slot 2
  CHECK(at(14.0, 0.35) == 1);   // back over the edge: slot 2 holds
  CHECK(at(11.0, 0.36) == 0);
  CHECK(at(340.0, 0.37) == 0);  // across the top
  CHECK(at(335.0, 0.38) == 9);
  CHECK(at(346.0, 0.39) == 9);   // slot 10's own margin
  CHECK(at(5.0, 0.40) == 0);
  stickTo(p, RightX, RightY, 0.0, 0.0);
  w.step(p, 0.41);
  CHECK(at(57.0, 0.42) == 2);   // a fresh push picks the slot it points at
  WheelLogic fresh;  // nothing highlighted yet: no margin
  PadSnapshot q;
  q.b[LeftShoulder] = true;
  fresh.step(q, 0.0);
  fresh.step(q, 0.3);
  stickTo(q, LeftX, LeftY, 20.0);
  CHECK(fresh.step(q, 0.31).view.highlight == 1);
}

static void testTap() {
  WheelLogic w;
  PadSnapshot p;
  p.b[LeftShoulder] = true;
  auto o = w.step(p, 0.0);
  CHECK(!o.pad.b[LeftShoulder]);
  CHECK(w.mode() == WheelMode::Pending);
  p.b[LeftShoulder] = false;
  o = w.step(p, 0.1);
  CHECK(o.pad.b[LeftShoulder]);  // the tap reaches Adanos
  CHECK(o.actions.empty());
  o = w.step(p, 0.11);
  CHECK(o.pad.b[LeftShoulder]);
  o = w.step(p, 0.2);
  CHECK(!o.pad.b[LeftShoulder]);
  CHECK(w.mode() == WheelMode::Idle);
}

static void testHoldChooseSlot5() {
  WheelLogic w;
  PadSnapshot p;
  p.b[LeftShoulder] = true;
  w.step(p, 0.0);
  auto o = w.step(p, 0.1);
  CHECK(!o.view.visible);
  o = w.step(p, 0.3);
  CHECK(o.view.visible);
  CHECK(w.mode() == WheelMode::Open);
  p.b[South] = false;
  stickTo(p, RightX, RightY, 4 * 36.0);  // towards slot 5
  o = w.step(p, 0.35);
  CHECK(o.view.highlight == 4);
  CHECK(o.pad.a[RightX] == 0 && o.pad.a[RightY] == 0);  // camera rests
  CHECK(!o.pad.b[LeftShoulder]);
  p.b[LeftShoulder] = false;  // release with the stick still pushed
  o = w.step(p, 0.4);
  CHECK(o.actions.size() == 1 && o.actions[0].act == Act::UseSlot && o.actions[0].slot == 4);
  CHECK(!o.view.visible);
  CHECK(o.pad.a[RightX] == 0);  // the flick that picked the slot does not turn the camera
  o = w.step(p, 0.45);
  CHECK(o.pad.a[RightX] == 0);
  p.a[RightX] = p.a[RightY] = 0;
  w.step(p, 0.5);
  stickTo(p, RightX, RightY, 90.0);
  o = w.step(p, 0.55);
  CHECK(o.pad.a[RightX] > 30000);  // passes again
}

// Pick a slot with the left stick, let go of the wheel button, keep walking: after a moment the
// hero moves again (it used to stand still until the stick came back to the centre).
static void testWalkOnAfterUse() {
  WheelLogic w;
  PadSnapshot p;
  p.b[LeftShoulder] = true;
  w.step(p, 0.0);
  w.step(p, 0.3);
  stickTo(p, LeftX, LeftY, 4 * 36.0);
  auto o = w.step(p, 0.35);
  CHECK(o.view.highlight == 4);
  p.b[LeftShoulder] = false;
  o = w.step(p, 0.4);
  CHECK(o.actions.size() == 1 && o.actions[0].slot == 4);
  CHECK(o.pad.a[LeftX] == 0 && o.pad.a[LeftY] == 0);  // no step towards the slot
  o = w.step(p, 0.55);
  CHECK(o.pad.a[LeftX] == 0);  // still within the grace
  o = w.step(p, 0.61);
  CHECK(o.pad.a[LeftX] == p.a[LeftX] && o.pad.a[LeftY] == p.a[LeftY]);  // walking again
  stickTo(p, LeftX, LeftY, 0.0);  // and turning freely, without passing the centre
  o = w.step(p, 0.7);
  CHECK(o.pad.a[LeftY] < -30000);
}

static void testDismissAndNothing() {
  WheelLogic w;
  PadSnapshot p;
  p.b[LeftShoulder] = true;
  w.step(p, 0.0);
  w.step(p, 0.3);
  stickTo(p, LeftX, LeftY, 72.0);
  auto o = w.step(p, 0.35);
  CHECK(o.view.highlight == 2);
  CHECK(o.pad.a[LeftX] == 0);  // hero does not walk
  p.a[LeftX] = p.a[LeftY] = 0;
  p.b[East] = true;
  o = w.step(p, 0.4);
  CHECK(w.mode() == WheelMode::Dismissed);
  CHECK(!o.view.visible);
  CHECK(!o.pad.b[East]);
  p.b[LeftShoulder] = false;
  o = w.step(p, 0.5);
  CHECK(o.actions.empty());
  CHECK(!o.pad.b[East]);  // East still held: latched
  p.b[East] = false;
  w.step(p, 0.55);
  p.b[East] = true;
  o = w.step(p, 0.6);
  CHECK(o.pad.b[East]);

  WheelLogic w2;
  PadSnapshot q;
  q.b[LeftShoulder] = true;
  w2.step(q, 0.0);
  w2.step(q, 0.3);
  q.b[LeftShoulder] = false;
  o = w2.step(q, 0.5);
  CHECK(o.actions.empty());
  CHECK(!o.pad.b[LeftShoulder]);  // a hold that opened the wheel is no tap
}

static void testShortcuts() {
  WheelLogic w;
  PadSnapshot p;
  p.b[LeftShoulder] = true;
  w.step(p, 0.0);
  p.b[West] = true;
  auto o = w.step(p, 0.05);
  CHECK(o.actions.size() == 1 && o.actions[0].act == Act::HealthPotion);  // X: health, the default
  CHECK(!o.pad.b[West]);
  p.b[LeftShoulder] = false;
  o = w.step(p, 0.1);
  CHECK(!o.pad.b[LeftShoulder]);  // used as a chord: no tap
  CHECK(!o.pad.b[West]);
  o = w.step(p, 0.2);
  CHECK(!o.pad.b[LeftShoulder]);
  p.b[West] = false;
  w.step(p, 0.25);

  WheelLogic same;  // both in one frame
  PadSnapshot s;
  s.b[LeftShoulder] = s.b[North] = true;
  o = same.step(s, 0.0);
  CHECK(o.actions.size() == 1 && o.actions[0].act == Act::ManaPotion);  // Y: mana
  CHECK(!o.pad.b[North]);

  WheelLogic open;  // in the open wheel
  PadSnapshot q;
  q.b[LeftShoulder] = true;
  open.step(q, 0.0);
  open.step(q, 0.3);
  q.b[South] = true;
  o = open.step(q, 0.35);
  CHECK(o.actions.size() == 1 && o.actions[0].act == Act::StaminaPotion);
  CHECK(open.mode() == WheelMode::Open);
}

static void testDpadAndPassThrough() {
  WheelLogic w;
  PadSnapshot p;
  p.b[South] = true;
  p.a[RightTrigger] = 20000;
  auto o = w.step(p, 0.0);
  CHECK(o.pad.b[South] && o.pad.a[RightTrigger] == 20000);
  p = PadSnapshot{};
  p.b[LeftShoulder] = true;
  w.step(p, 0.1);
  w.step(p, 0.4);
  auto press = [&](int b, double t) {
    p.b[b] = true;
    auto r = w.step(p, t);
    p.b[b] = false;
    w.step(p, t + 0.01);
    return r.view.highlight;
  };
  CHECK(press(DpadRight, 0.5) == 0);
  CHECK(press(DpadRight, 0.6) == 1);
  CHECK(press(DpadLeft, 0.7) == 0);
  CHECK(press(DpadLeft, 0.8) == 9);
}

// Shortcuts on any button, quick slots used directly, Close anywhere, and the row's order.
static void testCustomShortcuts() {
  ActionEvent a;
  CHECK(parseAction("Slot3", a) && a.act == Act::UseSlot && a.slot == 2);
  CHECK(parseAction(" slot 10 ", a) && a.act == Act::UseSlot && a.slot == 9);
  CHECK(parseAction("QuickSlot1", a) && a.act == Act::UseSlot && a.slot == 0);
  CHECK(parseAction("Health", a) && a.act == Act::HealthPotion);
  CHECK(parseAction("close", a) && a.act == Act::Close);
  CHECK(parseAction("None", a) && a.act == Act::None);
  CHECK(parseAction("", a) && a.act == Act::None);
  CHECK(!parseAction("Slot11", a) && !parseAction("Slot0", a) && !parseAction("Slotx", a) && !parseAction("Jump", a));
  CHECK(actionCode({Act::UseSlot, 2}) == 2 && actionCode({Act::ManaPotion}) == 11 && actionCode({Act::Close}) == kCodeClose);
  CHECK(actionCode({}) == -1);

  WheelConfig c;  // the defaults: X health, Y mana, A stamina, B close
  auto row = shortcutRow(c, nullptr);
  CHECK((row == std::vector<RowEntry>{{West, 10}, {North, 11}, {South, 12}, {East, kCodeClose}}));
  c.shortcut[DpadUp] = {Act::UseSlot, 2};      // LB + up: quick slot 3
  c.shortcut[RightShoulder] = {Act::Close};    // RB closes too
  c.shortcut[East] = {};
  row = shortcutRow(c, nullptr);  // no order: potions, quick slots, then Close
  CHECK((row == std::vector<RowEntry>{{West, 10}, {North, 11}, {South, 12}, {DpadUp, 2}, {RightShoulder, kCodeClose}}));
  const std::vector<int> order = {kCodeClose, 2, 11, 12, 5};  // slot 6 has no button: left out
  row = shortcutRow(c, &order);
  CHECK((row == std::vector<RowEntry>{{RightShoulder, kCodeClose}, {DpadUp, 2}, {North, 11}, {South, 12}}));
  const std::vector<int> none;
  CHECK(shortcutRow(c, &none).empty());  // an empty order hides the row

  WheelLogic w(c);
  PadSnapshot p;
  p.b[LeftShoulder] = true;
  w.step(p, 0.0);
  p.b[DpadUp] = true;  // before the wheel opens
  auto o = w.step(p, 0.05);
  CHECK(o.actions.size() == 1 && o.actions[0] == (ActionEvent{Act::UseSlot, 2}));
  CHECK(!o.pad.b[DpadUp]);
  p.b[DpadUp] = false;
  w.step(p, 0.1);
  w.step(p, 0.3);
  CHECK(w.mode() == WheelMode::Open);
  p.b[DpadUp] = true;  // in the open wheel: the shortcut again, and no step
  o = w.step(p, 0.35);
  CHECK(o.actions.size() == 1 && o.actions[0].slot == 2 && o.view.highlight == -1);
  p.b[DpadUp] = false;
  w.step(p, 0.4);
  p.b[DpadDown] = true;  // a free direction still steps
  o = w.step(p, 0.45);
  CHECK(o.view.highlight == 0);
  p.b[DpadDown] = false;
  w.step(p, 0.5);
  p.b[East] = true;  // B has nothing now: neither closes nor fires
  o = w.step(p, 0.55);
  CHECK(o.actions.empty() && w.mode() == WheelMode::Open);
  p.b[East] = false;
  w.step(p, 0.6);
  p.b[RightShoulder] = true;  // RB closes without using slot 1
  w.step(p, 0.65);
  CHECK(w.mode() == WheelMode::Dismissed);
  p.b[LeftShoulder] = false;
  o = w.step(p, 0.7);
  CHECK(o.actions.empty() && w.mode() == WheelMode::Idle);
}

// Adanos's memory, made up: regions of bytes at fixed addresses.
class FakeMemory : public MemoryView {
 public:
  std::map<uint64_t, std::vector<uint8_t>> regions;
  bool read(uint64_t addr, void* out, size_t n) const override {
    auto it = regions.upper_bound(addr);
    if (it == regions.begin()) return false;
    --it;
    if (addr + n > it->first + it->second.size()) return false;
    if (n) std::memcpy(out, it->second.data() + (addr - it->first), n);
    return true;
  }
  void forEachRegion(const std::function<bool(uint64_t, size_t)>& f) const override {
    for (const auto& [b, v] : regions)
      if (!f(b, v.size())) break;
  }
  void put(uint64_t addr, const void* p, size_t n) {
    auto it = --regions.upper_bound(addr);
    std::memcpy(it->second.data() + (addr - it->first), p, n);
  }
  template <typename T>
  void put(uint64_t addr, const T& v) { put(addr, &v, sizeof v); }
  void list(uint64_t header, uint64_t begin, const std::vector<HeroStack>& s, size_t cap) {
    put(begin, s.data(), s.size() * sizeof(HeroStack));
    const uint64_t h[3] = {begin, begin + s.size() * sizeof(HeroStack), begin + cap * sizeof(HeroStack)};
    put(header, h, sizeof h);
  }
};

static bool hasNote(const std::vector<std::string>& notes, const char* part) {
  for (const auto& n : notes)
    if (n.find(part) != std::string::npos) return true;
  return false;
}

// Problems only: the last two lines always name the shortcuts and the row.
static size_t problems(const std::vector<std::string>& notes) {
  size_t n = 0;
  for (const auto& x : notes)
    if (x.rfind("shortcuts ", 0) != 0 && x.rfind("bar ", 0) != 0) ++n;
  return n;
}

// A settings file as shipped: the defaults, the potions on X / Y / A, Close on B, nothing to complain about.
static void checkShippedSettings(const WheelSettings& s, const std::vector<std::string>& notes, double hold) {
  CHECK(problems(notes) == 0);
  for (const auto& n : notes) std::printf("  Config: %s\n", n.c_str());
  CHECK(s.wheel.wheelButton == LeftShoulder);
  CHECK(std::fabs(s.wheel.holdTime - hold) < 1e-9);
  CHECK(s.wheel.shortcut[West].act == Act::HealthPotion);
  CHECK(s.wheel.shortcut[North].act == Act::ManaPotion);
  CHECK(s.wheel.shortcut[South].act == Act::StaminaPotion);
  CHECK(s.wheel.shortcut[East].act == Act::Close);
  int others = 0;
  for (int b = 0; b < BtnCount; ++b)
    if (b != West && b != North && b != South && b != East && s.wheel.shortcut[static_cast<size_t>(b)].act != Act::None)
      ++others;
  CHECK(others == 0);
  CHECK((s.bar == std::vector<RowEntry>{{West, 10}, {North, 11}, {South, 12}, {East, kCodeClose}}));
}

static void testWheelSettings() {
  {  // no file: the defaults, the row shows every shortcut
    Ini ini;
    std::vector<std::string> notes;
    const WheelSettings s = readWheelSettings(ini, notes);
    checkShippedSettings(s, notes, 0.2);
    CHECK(hasNote(notes, "shortcuts South stamina potion, East close, West health potion, North mana potion"));
    CHECK(hasNote(notes, "bar West, North, South, East"));
  }
  {  // the template shipped in the folder
    Ini ini;
    CHECK(ini.load(fromUtf8(G3PAD_SOURCE_DIR "/G3PadAdanos.ini")));
    std::vector<std::string> notes;
    std::printf("shipped G3PadAdanos.ini:\n");
    checkShippedSettings(readWheelSettings(ini, notes), notes, 0.2);
  }
  {  // a file with its own layout, aliases and mistakes
    Ini ini;
    ini.parse(
        "[Wheel]\nButton = RB\nHoldTime = 3\n"
        "[Shortcuts]\nX = Slot3\nup = mana\nRightShoulder = Close\nPaddle9 = Health\nY = Drink\n"
        "Circle = close\nP2 = Health Potion\nm1 = slot 10\n"
        "[Bar]\nOrder = Close; slot 3, Stamina, Banana, ManaPotion,, slot3, HealthPotion\n");
    std::vector<std::string> notes;
    const WheelSettings s = readWheelSettings(ini, notes);
    for (const auto& n : notes) std::printf("  Config: %s\n", n.c_str());
    CHECK(s.wheel.wheelButton == RightShoulder);
    CHECK(std::fabs(s.wheel.holdTime - 0.2) < 1e-9);
    CHECK(hasNote(notes, "HoldTime 3.00 outside 0.1-1.0, using 0.20"));
    CHECK((s.wheel.shortcut[West] == ActionEvent{Act::UseSlot, 2}));
    CHECK(s.wheel.shortcut[DpadUp].act == Act::ManaPotion);
    CHECK(s.wheel.shortcut[East].act == Act::Close);
    CHECK(s.wheel.shortcut[RightPaddle2].act == Act::HealthPotion);
    CHECK((s.wheel.shortcut[Misc1] == ActionEvent{Act::UseSlot, 9}));
    CHECK(s.wheel.shortcut[RightShoulder].act == Act::None);  // the wheel button
    CHECK(s.wheel.shortcut[North].act == Act::None);          // unknown action
    CHECK(s.wheel.shortcut[South].act == Act::None);          // not listed: no default once the section has lines
    CHECK(hasNote(notes, "RightShoulder opens the wheel and cannot also be a shortcut"));
    CHECK(hasNote(notes, "unknown button 'paddle9' in [Shortcuts]"));
    CHECK(hasNote(notes, "unknown action 'Drink' for North"));
    CHECK(hasNote(notes, "unknown entry 'Banana' in [Bar] Order"));
    CHECK(hasNote(notes, "[Bar] Order lists stamina potion, but no button has it in [Shortcuts]"));
    CHECK(problems(notes) == 6);
    // Close, slot 3, (stamina: no button), (Banana), mana, (slot 3 again), health
    CHECK((s.bar == std::vector<RowEntry>{{East, kCodeClose}, {West, 2}, {DpadUp, 11}, {RightPaddle2, 10}}));
    CHECK(hasNote(notes, "bar East, West, DpadUp, RightPaddle2"));
  }
  {  // an empty Order hides the row; the shortcuts still work
    Ini ini;
    ini.parse("[Bar]\nOrder =\n");
    std::vector<std::string> notes;
    const WheelSettings s = readWheelSettings(ini, notes);
    CHECK(s.bar.empty());
    CHECK(hasNote(notes, "bar hidden"));
    CHECK(s.wheel.shortcut[West].act == Act::HealthPotion);
    CHECK(problems(notes) == 0);
  }
  {  // no Close anywhere: said once in the log
    Ini ini;
    ini.parse("[Wheel]\nButton = nonsense\n[Shortcuts]\nSouth = None\n");
    std::vector<std::string> notes;
    const WheelSettings s = readWheelSettings(ini, notes);
    CHECK(s.wheel.wheelButton == LeftShoulder);
    CHECK(hasNote(notes, "unknown wheel button 'nonsense', using LeftShoulder"));
    CHECK(hasNote(notes, "shortcuts none"));
    CHECK(hasNote(notes, "no button has Close"));
    CHECK(s.bar.empty());
    CHECK(hasNote(notes, "bar hidden"));
  }
  {  // the wheel on Y: Y's default shortcut goes, the row follows
    Ini ini;
    ini.parse("[Wheel]\nButton = Triangle\n");
    std::vector<std::string> notes;
    const WheelSettings s = readWheelSettings(ini, notes);
    CHECK(s.wheel.wheelButton == North);
    CHECK(s.wheel.shortcut[North].act == Act::None);
    CHECK((s.bar == std::vector<RowEntry>{{West, 10}, {South, 12}, {East, kCodeClose}}));
  }
}

static void testLiveInventory() {
  auto G = [](int k) {
    Guid g;
    for (int i = 0; i < 16; ++i) g.b[i] = static_cast<uint8_t>(k * 37 + i * 11 + 1);
    return g;
  };
  const Guid fist = G(0), bow = G(1), potion = G(2), torch = G(3), arrow = G(4), meat = G(5);
  auto st = [](const Guid& g, int amount, int quick) {
    HeroStack s{};
    s.item = g;
    s.amount = amount;
    s.quickSlot = quick;
    return s;
  };
  FakeMemory mem;
  const uint64_t A = 0x5A5A00000000ull;  // the heap, 3 chunks of the search
  const uint64_t C = 0x3C3C00000000ull;  // one of our own thread stacks
  mem.regions[C].assign(1 << 16, 0);
  mem.regions[A].assign(3 << 20, 0);
  mem.put(A + 0x2000, fist);  // the fists' GUID alone: no list
  // Another character's list: starts with the fists, no quick slots.
  const uint64_t decoyHeader = A + 0x30008;
  mem.list(decoyHeader, A + 0x40000, {st(fist, 1, -1), st(meat, 1, -1), st(arrow, 5, -1)}, 4);
  // The hero's, its header across the boundary of two chunks of the search.
  std::vector<HeroStack> hero = {st(fist, 1, -1), st(bow, 1, 0),   st(potion, 12, 4), st(torch, 9, 2),
                                 st(arrow, 26, 3), st(meat, 3, -1), st(potion, 2, -1)};
  const uint64_t header = A + 0x1FFFF8, begin = A + 0x100040;
  mem.list(header, begin, hero, 10);

  HeroInventoryReader r(mem, fist);
  auto f = r.locate(-1, nullptr);
  CHECK(f.header == header && f.stacks == 7 && f.candidates == 2);
  CHECK(r.locate(3, nullptr).header == decoyHeader);  // Adanos's own count from the load comes first
  std::atomic<bool> cancel{true};
  CHECK(r.locate(-1, &cancel).header == 0);

  LiveInventory inv;
  CHECK(r.read(header, inv));
  CHECK(inv.stacks == 7);
  CHECK(inv.slot[0] == bow && inv.amount[0] == 1);
  CHECK(inv.slot[2] == torch && inv.amount[2] == 9);
  CHECK(inv.slot[3] == arrow && inv.amount[3] == 26);
  CHECK(inv.slot[4] == potion && inv.amount[4] == 12);
  CHECK(inv.slot[1].isNull() && inv.amount[1] == 0);
  CHECK(inv.count(potion) == 14 && inv.count(G(9)) == 0);

  // The player puts the meat on slot 2 and takes the bow off slot 1 in the inventory: the next read
  // has it (this is what the wheel used to miss until the next save).
  const size_t quick = offsetof(HeroStack, quickSlot);
  mem.put(begin + 5 * sizeof(HeroStack) + quick, int32_t{1});
  mem.put(begin + 1 * sizeof(HeroStack) + quick, int32_t{-1});
  CHECK(r.read(header, inv));
  CHECK(inv.slot[1] == meat && inv.amount[1] == 3);
  CHECK(inv.slot[0].isNull());

  // The list grows and moves; the old buffer is left behind as it was (freed memory).
  const uint64_t oldBegin = begin, moved = A + 0x280000;
  hero.push_back(st(torch, 1, 5));
  mem.list(header, moved, hero, 16);
  CHECK(r.read(header, inv));
  CHECK(inv.stacks == 8 && inv.slot[5] == torch && inv.count(torch) == 10);

  // A stale copy of the header on one of our own stacks still points at the old buffer, which still
  // looks right and has the count Adanos logged at the load. Our stacks are left out of the search.
  const uint64_t stale[3] = {oldBegin, oldBegin + 7 * sizeof(HeroStack), oldBegin + 10 * sizeof(HeroStack)};
  mem.put(C + 0x800, stale, sizeof stale);
  CHECK(r.locate(7, nullptr).header == C + 0x800);  // the hazard
  HeroInventoryReader own(mem, fist);
  own.skip(C, C + (1 << 16));
  f = own.locate(7, nullptr);
  CHECK(f.header == header && f.stacks == 8);

  // Damage: a header that does not lead to the fists, a record that is no stack.
  mem.put(header, A + 0x1000);
  CHECK(!r.read(header, inv));
  mem.list(header, moved, hero, 16);
  mem.put(moved + 2 * sizeof(HeroStack) + offsetof(HeroStack, zero), int32_t{7});
  CHECK(!r.read(header, inv));
  mem.put(moved + 2 * sizeof(HeroStack) + offsetof(HeroStack, zero), int32_t{0});
  CHECK(r.read(header, inv));
  CHECK(!r.read(A + 0x10, inv) && !r.read(0x1234, inv));

  CHECK(ProcessMemory(GetCurrentProcess()).ownProcess());
}

// A running Adanos (G3PAD_ADANOS_PID=<process id>): finds the hero's stacks from outside the process
// and lists the quick slots by item id.
static void testAdanosProcess(const std::wstring& game) {
  char pid[32] = {};
  if (!GetEnvironmentVariableA("G3PAD_ADANOS_PID", pid, sizeof pid) || !*pid) return;
  HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, static_cast<DWORD>(std::atoi(pid)));
  CHECK(h != nullptr);
  if (!h) return;
  ImageLibrary images;
  CHECK(images.open(game));
  const auto& guids = images.itemGuids();
  Guid fist;
  Guid::fromHex("5e6ca17c30a967489b27269fec4499ee", fist);
  ProcessMemory mem(h);
  CHECK(!mem.ownProcess());
  HeroInventoryReader r(mem, fist);
  const ULONGLONG t0 = GetTickCount64();
  const auto f = r.locate(-1, nullptr);
  std::printf("Adanos %s: %d stacks at %llx in %.1f s (%.0f MiB, %d lists start with the fists)\n", pid, f.stacks,
              static_cast<unsigned long long>(f.header), (GetTickCount64() - t0) / 1000.0, f.searchedMiB, f.candidates);
  CHECK(f.header != 0);
  LiveInventory inv;
  CHECK(f.header && r.read(f.header, inv));
  std::printf("Adanos quick slots:");
  int known = 0;
  for (int i = 0; i < 10; ++i) {
    auto it = guids.find(inv.slot[static_cast<size_t>(i)]);
    const std::string id = inv.slot[static_cast<size_t>(i)].isNull() ? "-" : it == guids.end() ? "?" : it->second;
    known += it != guids.end();
    std::printf(" [%s x%d]", id.c_str(), inv.amount[static_cast<size_t>(i)]);
  }
  std::printf("\n");
  CHECK(known > 0);
  int unknown = 0;
  for (const auto& [g, n] : inv.items) unknown += guids.count(g) ? 0 : 1;
  CHECK(unknown == 0);  // every stack's item has a template
  CloseHandle(h);
}

static void testKeys() {
  KeyCode k = parseKeyToken("k6");
  CHECK(k.valid && k.scan == 0x06 && !k.extended);
  k = parseKeyToken("k14b");
  CHECK(k.valid && k.scan == 0x4b && k.extended);
  CHECK(!parseKeyToken("m1").valid);
  CHECK(!parseKeyToken("-").valid);
  CHECK(!parseKeyToken("wu").valid);
  k = parseKeyBinding("m1 k21");
  CHECK(k.valid && k.scan == 0x21);
  Ini ini;
  ini.parse("[Keys]\nkey-quick-slot-5=k10 -\nkey-health-potion=k47 -\nkey-mana-potion=- -\n");
  AdanosKeys keys = loadAdanosKeys(ini);
  CHECK(keys.slot[4].valid && keys.slot[4].scan == 0x10);
  CHECK(keys.health.scan == 0x47);
  CHECK(!keys.mana.valid);
  CHECK(!keys.slot[0].valid);
}

static void testLogTracker() {
  LogTracker t;
  t.feed("Languages: text German, voice english\r\nGame: H:\\G3 (H:\\Games\\Adanos\\game-path.txt)\r\nDisplay: exc");
  CHECK(t.textLanguage == "German");
  CHECK(t.gameDir == L"H:\\G3");
  CHECK(t.exclusiveFullscreen == -1);
  t.feed("lusive fullscreen 2560x1440 on \\\\.\\DISPLAY1\r\nQuick slot 2 used: It_Torch_Burning\r\n");
  CHECK(t.exclusiveFullscreen == 1);
  CHECK(t.usedSince[1] == "It_Torch_Burning");
  t.feed("Save: wrote C:\\Users\\x\\Documents\\Adanos\\Saves\\save_0001.json (46 NPCs) in 3 ms\r\n");
  CHECK(t.currentSave == L"C:\\Users\\x\\Documents\\Adanos\\Saves\\save_0001.json");
  CHECK(t.usedSince[1].empty());
  t.feed("Quick slot 10 used: It_Bow_Hunting\n");
  CHECK(t.usedSince[9] == "It_Bow_Hunting");
  t.feed("Quick slot 0 used: It_Food_Meat\n");  // the tenth slot by its key
  CHECK(t.usedSince[9] == "It_Food_Meat");
  CHECK(t.worldEvents == 0 && t.heroStacks == -1);
  t.feed("Game simulation: player at (1, 2, 3)\n");
  CHECK(t.worldEvents == 1 && t.heroStacks == -1);
  t.feed("Save: restored C:\\x\\save_0003.json: 46 NPCs, 210 hero stacks, 3 quests\n");
  CHECK(t.worldEvents == 2 && t.heroStacks == 210);
  t.feed("Save: loaded C:\\x\\save_0003.json in place\n");
  CHECK(t.worldEvents == 3 && t.heroStacks == 210);
}

// Gothic 3's own pictures: archive reader, image library, template icons, DDS decoding.
static void testGameImages(const std::wstring& game) {
  G3Pak lib;
  CHECK(lib.open(game + L"\\Data\\Library.pak"));
  const PakEntry* igl = lib.find("g3.igl");
  CHECK(igl != nullptr);
  std::string bytes;
  if (igl && lib.read(*igl, bytes)) {
    auto refs = parseImageLibrary(bytes);
    std::printf("image library: %zu pictures\n", refs.size());
    CHECK(refs.size() > 1000);
    auto it = refs.find("it_potion_health.tga");
    CHECK(it != refs.end());
    if (it != refs.end()) {
      CHECK(it->second.atlas == "g3_hud_it_alchemy_00.dds");
      CHECK(it->second.l == 331 && it->second.t == 265 && it->second.r == 395 && it->second.b == 329);
    }
  }
  ImageLibrary images;
  CHECK(images.open(game));
  CHECK(images.iconNameFor("It_Torch_Burning") == "it_torch.tga");
  CHECK(images.iconNameFor("It_Potion_Health") == "it_potion_health.tga");
  // "Arrow" lives in group "_Weapons_Bows_World"; "Written_Story_It_Book_Arrow" is a book, not it.
  CHECK(images.iconNameFor("Arrow") == "arrow.tga");
  CHECK(images.iconNameFor("It_Book_Arrow") != "arrow.tga");
  CHECK(images.iconNameFor("It_1H_OrcSlayer_01") == "it_1h_orcslayer_01.tga");
  CHECK(images.iconNameFor("It_Bow_Hunting") == "it_bow_hunting.tga");
  auto health = images.itemIcon("It_Potion_Health");
  CHECK(health && health->w == 64 && health->h == 64);
  if (health) {  // the flask is drawn, its corners are clear
    CHECK(health->px[3] == 0);
    CHECK(health->px[(32 * 64 + 32) * 4 + 3] > 0);
  }
  auto bar = images.picture("g3_hud_view_quickslots_back.tga");
  CHECK(bar && bar->w == 540 && bar->h == 56);
  CHECK(images.itemIcon("It_DoesNotExist_42") == nullptr);
  // Item template GUIDs: what Adanos's memory names its stacks by.
  const auto& guids = images.itemGuids();
  std::printf("item templates with a GUID: %zu\n", guids.size());
  CHECK(guids.size() > 700);  // 804 in Gothic 3 1.75
  auto idOf = [&](const char* hex) {
    Guid g;
    if (!Guid::fromHex(hex, g)) return std::string();
    auto it = guids.find(g);
    return it == guids.end() ? std::string() : lower(it->second);
  };
  CHECK(idOf("5e6ca17c30a967489b27269fec4499ee") == "fist");
  CHECK(idOf("afb494ac7a569f40b12c6aebf0a0d2d6") == "it_potion_health");
  CHECK(idOf("66dd79b484c12946a81cd36fb8879cee") == "arrow");
  CHECK(idOf("5a856d3f52dd8b4f8d197df7e327ba66").find("torch") != std::string::npos);
  std::printf("GUIDs: torch %s, gold %s\n", idOf("5a856d3f52dd8b4f8d197df7e327ba66").c_str(),
              idOf("708696aa2b91a6409241715851931dd2").c_str());
  // The compass's pictures the wheel is drawn after: the needle is a star whose north point (the wheel's
  // pointer) is the fleur-de-lis on a spear, narrow at the top, clear beside it.
  auto needle = images.picture("g3_hud_icon_misc_compass_needle.tga");
  CHECK(needle && needle->w == 200 && needle->h == 200);
  CHECK(images.picture("g3_hud_icon_misc_compass.tga") != nullptr);
  if (needle && needle->w == 200 && needle->h == 200) {
    auto a = [&](int x, int y) { return needle->px[(static_cast<size_t>(y) * 200 + x) * 4 + 3]; };
    CHECK(a(100, 2) > 200 && a(100, 50) > 200);  // the tip, the spear under the fleur-de-lis
    CHECK(a(80, 2) == 0 && a(120, 2) == 0);      // clear beside the tip
    CHECK(a(70, 50) == 0 && a(130, 50) == 0);    // and beside the spear, above the diagonal points
  }
}

// The small picture Adanos stores in each save (BC1, base64): a real view of the game, used here as the
// scene behind the wheel in preview renders.
static std::shared_ptr<Image> saveThumbnail(const std::string& json) {
  try {
    auto j = nlohmann::json::parse(json);
    const auto& t = j.at("thumbnail");
    auto number = [](const nlohmann::json& v) { return v.is_string() ? std::stoi(v.get<std::string>()) : v.get<int>(); };
    const int w = number(t.at("width")), h = number(t.at("height"));
    const std::string b64 = t.at("bc1").get<std::string>();
    std::vector<uint8_t> raw;
    unsigned acc = 0;
    int bits = 0;
    for (char ch : b64) {
      const int v = ch >= 'A' && ch <= 'Z'   ? ch - 'A'
                    : ch >= 'a' && ch <= 'z' ? ch - 'a' + 26
                    : ch >= '0' && ch <= '9' ? ch - '0' + 52
                    : ch == '+'              ? 62
                    : ch == '/'              ? 63
                                             : -1;
      if (v < 0) continue;
      acc = (acc << 6) | static_cast<unsigned>(v);
      bits += 6;
      if (bits >= 8) {
        bits -= 8;
        raw.push_back(static_cast<uint8_t>(acc >> bits));
      }
    }
    if (w <= 0 || h <= 0 || raw.size() < static_cast<size_t>(w / 4) * (h / 4) * 8) return nullptr;
    auto img = std::make_shared<Image>();
    img->w = w;
    img->h = h;
    img->px.assign(static_cast<size_t>(w) * h * 4, 255);
    auto channel = [](unsigned c, int k) {  // RGB565 to 8 bits: k 0 blue, 1 green, 2 red
      const unsigned v = k == 2 ? (c >> 11) & 31 : k == 1 ? (c >> 5) & 63 : c & 31;
      return k == 1 ? static_cast<int>(v * 255 / 63) : static_cast<int>(v * 255 / 31);
    };
    size_t o = 0;
    for (int by = 0; by < h / 4; ++by)
      for (int bx = 0; bx < w / 4; ++bx, o += 8) {
        const unsigned c0 = raw[o] | raw[o + 1] << 8, c1 = raw[o + 2] | raw[o + 3] << 8;
        const unsigned idx = raw[o + 4] | raw[o + 5] << 8 | raw[o + 6] << 16 | static_cast<unsigned>(raw[o + 7]) << 24;
        int pal[4][3];
        for (int k = 0; k < 3; ++k) {
          pal[0][k] = channel(c0, k);
          pal[1][k] = channel(c1, k);
          pal[2][k] = c0 > c1 ? (2 * pal[0][k] + pal[1][k]) / 3 : (pal[0][k] + pal[1][k]) / 2;
          pal[3][k] = c0 > c1 ? (pal[0][k] + 2 * pal[1][k]) / 3 : 0;
        }
        for (int py = 0; py < 4; ++py)
          for (int px = 0; px < 4; ++px) {
            const int sel = (idx >> (2 * (py * 4 + px))) & 3;
            uint8_t* d = &img->px[(static_cast<size_t>(by * 4 + py) * w + bx * 4 + px) * 4];
            for (int k = 0; k < 3; ++k) d[k] = static_cast<uint8_t>(pal[sel][k]);
          }
      }
    return img;
  } catch (...) {
    return nullptr;
  }
}

static void testPointer() {
  CHECK(degreesFromStick(0, -32767, 0.5) == 0);
  CHECK(degreesFromStick(32767, 0, 0.5) == 90);
  CHECK(degreesFromStick(0, 32767, 0.5) == 180);
  CHECK(degreesFromStick(-32767, 0, 0.5) == 270);
  CHECK(degreesFromStick(8000, 8000, 0.5) == -1);
  // The view carries the stick's direction while it selects, and none at rest.
  WheelLogic w;
  PadSnapshot p;
  p.b[LeftShoulder] = true;
  w.step(p, 0.0);
  w.step(p, 0.3);
  stickTo(p, RightX, RightY, 100.0);
  StepOut o = w.step(p, 0.31);
  CHECK(o.view.visible && o.view.highlight == 3 && o.view.pointer == 100);
  stickTo(p, RightX, RightY, 0.0, 0.0);
  o = w.step(p, 0.32);
  CHECK(o.view.highlight == 3 && o.view.pointer == -1);
}

static void testSounds(const std::wstring& game) {
  UiSounds s;
  CHECK(s.load(game));
  const char* names[] = {"open", "select", "close", "use", "deny"};
  std::printf("sounds:");
  for (int i = 0; i < static_cast<int>(UiSound::Count); ++i) {
    const double sec = s.seconds(static_cast<UiSound>(i));
    std::printf(" %s %.2f s", names[i], sec);
    CHECK(sec > 0.02 && sec < 3.0);
  }
  const float v = adanosEffectsVolume(documentsDir() + L"\\Adanos\\Settings.ini");
  std::printf("; Adanos effects volume %.2f\n", v);
  CHECK(v >= 0.f && v <= 1.f);
  s.close();
}

// An environment variable, or the fallback when it is not set.
static std::wstring envOr(const wchar_t* name, const wchar_t* fallback) {
  wchar_t buf[1024];
  const DWORD n = GetEnvironmentVariableW(name, buf, 1024);
  return n > 0 && n < 1024 ? std::wstring(buf, n) : std::wstring(fallback);
}

// The tests on real game data need Gothic 3: G3PAD_GAME_DIR, or Steam's default folder. G3PAD_INSTALL_DIR,
// when set, is a G3PadAdanos folder whose own G3PadAdanos.ini is checked too.
static void testRealData(const std::wstring& outDir) {
  const std::wstring game = envOr(L"G3PAD_GAME_DIR", L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Gothic 3");
  const std::wstring docs = documentsDir() + L"\\Adanos";
  if (!fileExists(game + L"\\Data\\Strings.pak")) {
    std::printf("skip: Gothic 3 not found in %s (set G3PAD_GAME_DIR)\n", toUtf8(game).c_str());
    return;
  }
  std::u16string text;
  std::string err;
  CHECK(loadStringTable(game + L"\\Data\\Strings.pak", text, err));
  auto langs = parseLanguages(text);
  CHECK(langs.size() >= 4 && langs[0] == "English");
  auto en = parseItemNames(text, languageIndex(langs, "English"));
  auto de = parseItemNames(text, languageIndex(langs, "de"));
  CHECK(en[lower("It_Potion_Health")] == L"Healing potion");
  CHECK(de[lower("It_Potion_Health")] == L"Heiltrank");
  std::printf("names: %zu English, %zu German\n", en.size(), de.size());
  {
    const std::wstring install = envOr(L"G3PAD_INSTALL_DIR", L"");  // a player's own settings
    Ini ini;
    if (!install.empty() && ini.load(install + L"\\G3PadAdanos.ini")) {
      std::vector<std::string> notes;
      std::printf("installed G3PadAdanos.ini:\n");
      const WheelSettings s = readWheelSettings(ini, notes);
      for (const auto& n : notes) std::printf("  Config: %s\n", n.c_str());
      CHECK(problems(notes) == 0);  // whatever the player chose, the layer understands all of it
      CHECK(s.wheel.holdTime >= 0.1 && s.wheel.holdTime <= 1.0);
    }
  }
  testGameImages(game);
  testSounds(game);
  testAdanosProcess(game);

  std::string save;
  std::wstring savePath = docs + L"\\Saves\\save_0001.json";
  if (readFileBytes(savePath, save)) {
    SaveSlots s = parseSaveSlots(save);
    CHECK(s.ok);
    CHECK(s.items[4] == "It_Potion_Health");
    std::printf("save %s: slots", s.savedAt.c_str());
    for (auto& i : s.items) std::printf(" [%s]", i.c_str());
    std::printf("\n");
  }

  GameDataService svc;
  GameDataService::Paths p;
  p.logFile = localAppDataDir() + L"\\Adanos\\Logs\\viewer.log";
  p.savesDir = docs + L"\\Saves";
  p.gameDirHint = game;
  svc.start(p, "auto", nullptr);
  svc.stop();  // the thread ran pollOnce at least once
  svc.pollOnce();
  GameSnapshot snap = svc.snapshot();
  std::printf("snapshot (%s, save %s):", snap.language.c_str(), toUtf8(snap.saveTime).c_str());
  for (auto& n : snap.slotNames) std::printf(" [%s]", toUtf8(n).c_str());
  std::printf("\n");
  int icons = 0;
  for (auto& i : snap.slotIcons) icons += i ? 1 : 0;
  std::printf("snapshot: %d slot icons, font %s, marble %s\n", icons, toUtf8(snap.uiFont).c_str(),
              snap.art.marble ? "yes" : "no");
  CHECK(snap.art.marble != nullptr);
  CHECK(snap.art.hud());  // the wheel is drawn as the HUD's compass
  // The pointer: the needle's north point, 24% of its width and 29% of its height (48 x 58 of 200 x 200).
  CHECK(snap.art.needle && snap.art.needle->w == 48 && snap.art.needle->h == 58);
  CHECK(snap.potionIcons[0] && snap.potionIcons[1] && snap.potionIcons[2]);

  if (outDir.empty()) return;
  WheelRenderer r;
  CHECK(r.init(game + L"\\Gothic3.ttf"));
  OverlayModel m;
  m.visible = true;
  m.highlight = 4;
  m.slotNames = snap.slotNames;
  m.slotIcons = snap.slotIcons;
  m.slotBound.fill(true);
  for (int k = 0; k < 3; ++k) {
    m.potionNames[k] = snap.potionNames[k];
    m.potionIcons[k] = snap.potionIcons[k];
    m.potionBound[k] = true;
  }
  m.art = snap.art;
  m.fontFace = snap.uiFont;
  m.saveTime = snap.saveTime;
  // The scene behind the wheel: the view stored in the newest save (what the live capture would see).
  std::shared_ptr<const Image> scene;
  for (const wchar_t* f : {L"\\Saves\\save_0002.json", L"\\Saves\\save_0001.json"}) {
    std::string js;
    if (!scene && readFileBytes(docs + f, js)) scene = saveThumbnail(js);
  }
  CHECK(scene != nullptr);
  CHECK(r.renderToPng(m, 2560, 1440, scene, outDir + L"\\wheel-xbox-1440p.png"));
  CHECK(r.renderToPng(m, 1024, 768, scene, outDir + L"\\wheel-xbox-768.png"));
  CHECK(r.renderToPng(m, 1920, 1080, scene, outDir + L"\\wheel-opening-60ms.png", 60.f));
  // Read live from Adanos: stack counts on slots and potions, no "as of save" line; no mana potion
  // left, so its shortcut is dimmed.
  OverlayModel lv = m;
  lv.live = true;
  lv.saveTime.clear();
  lv.slotAmounts = {1, 1, 9, 26, 1, 13, 58, 12, 0, 0};
  lv.slotEquipped = {true, true, false, false, false, false, true, false, false, false};  // sword, bow, fire arrows
  lv.potionAmounts[0] = 4;
  lv.potionAmounts[1] = 0;
  lv.potionAmounts[2] = 2;
  CHECK(r.renderToPng(lv, 1920, 1080, scene, outDir + L"\\wheel-live-1080p.png"));
  // A custom row: Close first, a quick slot on the D-pad, a paddle for mana, and stick clicks.
  OverlayModel cu = lv;
  cu.bar = {{East, kCodeClose}, {DpadUp, 2}, {RightPaddle1, 11}, {West, 10}, {RightStick, 5}};
  CHECK(r.renderToPng(cu, 1920, 1080, scene, outDir + L"\\wheel-custom-bar-1080p.png"));
  cu.bar.clear();  // [Bar] Order empty: no row
  CHECK(r.renderToPng(cu, 1920, 1080, scene, outDir + L"\\wheel-no-bar-1080p.png"));
  // The overlay draws every display frame while the wheel is up, blur included, on the GPU it shares
  // with the game: a frame must cost a small part of a 60 Hz frame.
  const double ms1440 = r.timeFrames(m, 2560, 1440, scene, 90), ms2160 = r.timeFrames(m, 3840, 2160, scene, 60);
  std::printf("GPU frame with live blur: %.2f ms at 1440p, %.2f ms at 2160p\n", ms1440, ms2160);
  CHECK(ms1440 > 0 && ms1440 < 8.0);
  // The same slots read with the [Overlay] Language setting, as the layer would: names match the icons.
  auto readIn = [&](const char* language) {
    GameDataService ls;
    ls.start(p, language, nullptr);
    ls.stop();
    ls.pollOnce();
    return ls.snapshot();
  };
  auto withNames = [](OverlayModel o, const GameSnapshot& s) {
    o.lang = uiLanguage(s.language);
    o.slotNames = s.slotNames;
    for (int k = 0; k < 3; ++k) o.potionNames[k] = s.potionNames[k];
    return o;
  };
  m.style = PadStyle::PlayStation;
  m.highlight = -1;
  m = withNames(m, readIn("German"));
  CHECK(m.lang == UiLang::German && m.potionNames[0] == L"Heiltrank");
  m.slotBound[7] = false;
  m.flash = 10;
  m.flashTick = GetTickCount64();
  CHECK(r.renderToPng(m, 1920, 1080, scene, outDir + L"\\wheel-ps-de-1080p.png"));

  // Polish: the wheel's own words in Polish, the item names from the game's Polish column.
  CHECK(uiLanguage("Polish") == UiLang::Polish && uiLanguage("polski") == UiLang::Polish &&
        uiLanguage("PL") == UiLang::Polish && uiLanguage("German") == UiLang::German &&
        uiLanguage("French") == UiLang::English && uiLanguage("") == UiLang::English);
  CHECK(languageIndex(langs, "Polski") >= 0);
  OverlayModel pm = withNames(m, readIn("Polski"));
  std::printf("Polish: %s, %s\n", toUtf8(pm.potionNames[0]).c_str(), toUtf8(pm.slotNames[3]).c_str());
  CHECK(pm.lang == UiLang::Polish && pm.potionNames[0] == L"Mikstura lecznicza");
  pm.style = PadStyle::Xbox;
  pm.highlight = 3;
  pm.slotBound[7] = true;
  pm.flash = -1;
  CHECK(r.renderToPng(pm, 1920, 1080, scene, outDir + L"\\wheel-xbox-pl-1080p.png"));

  // Stress: long names, an unbound slot highlighted, Nintendo glyphs, small wheel at 1080p.
  const wchar_t* longNames[10] = {L"Schwerer Zweihänder", L"Trank der Geschwindigkeit", L"Elixier der Stärke",
                                  L"Kristallschwert", L"Heiltrank", L"Spruchrolle: Feuerball", L"Brot",
                                  L"Gebratenes Fleisch", L"Bogen", L"Langer Schildbrecher des Paladins"};
  for (int i = 0; i < 10; ++i) m.slotNames[i] = longNames[i];
  m.highlight = 7;
  m.style = PadStyle::Nintendo;
  m.size = 0.8f;
  m.flash = -1;
  m.slotIcons = {};  // no game pictures: names and plain fills
  m.potionIcons[0] = m.potionIcons[1] = m.potionIcons[2] = nullptr;
  m.art = {};
  CHECK(r.renderToPng(m, 1920, 1080, nullptr, outDir + L"\\wheel-stress-0.8.png"));  // no capture: dim only
}

int wmain(int argc, wchar_t** argv) {
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  std::wstring out = argc > 1 ? argv[1] : L"";
  if (!out.empty()) logInit(out + L"\\tests.log", true);
  testSectors();
  testSectorHysteresis();
  testTap();
  testHoldChooseSlot5();
  testDismissAndNothing();
  testShortcuts();
  testDpadAndPassThrough();
  testCustomShortcuts();
  testWheelSettings();
  testKeys();
  testLogTracker();
  testPointer();
  testWalkOnAfterUse();
  testLiveInventory();
  testRealData(out);
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
