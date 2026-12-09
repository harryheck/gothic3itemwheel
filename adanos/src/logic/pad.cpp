#include "logic/pad.h"

#include <string>

#include "common/paths.h"

namespace g3pad {
namespace {
const char* kNames[BtnCount] = {
    "South", "East", "West", "North", "Back", "Guide", "Start", "LeftStick", "RightStick", "LeftShoulder",
    "RightShoulder", "DpadUp", "DpadDown", "DpadLeft", "DpadRight", "Misc1", "RightPaddle1", "LeftPaddle1",
    "RightPaddle2", "LeftPaddle2", "Touchpad", "Misc2", "Misc3", "Misc4", "Misc5", "Misc6"};

struct Alias {
  const char* name;
  int button;
};
const Alias kAliases[] = {
    {"a", South},       {"cross", South},  {"b", East},         {"circle", East},   {"x", West},
    {"square", West},   {"y", North},      {"triangle", North}, {"view", Back},     {"select", Back},
    {"share", Back},    {"menu", Start},   {"options", Start},  {"l3", LeftStick},  {"r3", RightStick},
    {"lb", LeftShoulder}, {"l1", LeftShoulder}, {"l", LeftShoulder}, {"rb", RightShoulder},
    {"r1", RightShoulder}, {"r", RightShoulder}, {"up", DpadUp}, {"down", DpadDown}, {"left", DpadLeft},
    {"right", DpadRight},
    // Paddles as an Xbox Elite controller labels them, and as the shortcut row shows them.
    {"p1", RightPaddle1}, {"p2", RightPaddle2}, {"p3", LeftPaddle1}, {"p4", LeftPaddle2},
    {"paddle1", RightPaddle1}, {"paddle2", RightPaddle2}, {"paddle3", LeftPaddle1}, {"paddle4", LeftPaddle2},
    {"m1", Misc1}, {"m2", Misc2}, {"m3", Misc3}, {"m4", Misc4}, {"m5", Misc5}, {"m6", Misc6}};
}  // namespace

int buttonFromName(std::string_view name) {
  std::string n = lower(trim(std::string(name)));
  for (int i = 0; i < BtnCount; ++i)
    if (n == lower(kNames[i])) return i;
  for (const auto& a : kAliases)
    if (n == a.name) return a.button;
  return -1;
}

const char* buttonName(int b) { return b >= 0 && b < BtnCount ? kNames[b] : "?"; }

}  // namespace g3pad
