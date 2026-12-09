#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace g3pad {

// Same numbering as SDL_GamepadButton / SDL_GamepadAxis (SDL 3.4), positional names.
enum Btn : int {
  South = 0, East, West, North, Back, Guide, Start, LeftStick, RightStick, LeftShoulder, RightShoulder,
  DpadUp, DpadDown, DpadLeft, DpadRight, Misc1, RightPaddle1, LeftPaddle1, RightPaddle2, LeftPaddle2,
  Touchpad, Misc2, Misc3, Misc4, Misc5, Misc6, BtnCount
};
enum Axis : int { LeftX = 0, LeftY, RightX, RightY, LeftTrigger, RightTrigger, AxisCount };

// Sticks -32768..32767 (Y positive = down), triggers 0..32767, as SDL's gamepad API reports them.
struct PadSnapshot {
  std::array<bool, BtnCount> b{};
  std::array<int16_t, AxisCount> a{};
  bool operator==(const PadSnapshot&) const = default;
};

// Pad families, for button glyphs.
enum class PadStyle { Xbox, PlayStation, Nintendo, Generic };

int buttonFromName(std::string_view name);  // "LeftShoulder", "L1", "LB" ... ; -1 if unknown
const char* buttonName(int b);

}  // namespace g3pad
