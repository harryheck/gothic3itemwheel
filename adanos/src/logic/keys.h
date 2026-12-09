#pragma once
#include <cstdint>
#include <string>
#include <string_view>

#include "logic/wheel_logic.h"

namespace g3pad {
class Ini;

// A keyboard key in Adanos's Settings.ini notation: "k6" = scan code 0x06 (the 5 key),
// "k14b" = E0-extended 0x4B (cursor left). Mouse ("m1"), wheel ("wu") and "-" are not keys.
struct KeyCode {
  uint16_t scan = 0;
  bool extended = false;
  bool valid = false;
  std::string binding;  // the Settings.ini value it came from, for the log
};

KeyCode parseKeyToken(std::string_view token);
KeyCode parseKeyBinding(std::string_view value);  // first keyboard token of "m1 k21"

struct AdanosKeys {
  KeyCode slot[10];
  KeyCode health, mana, stamina;
  const KeyCode& forAction(const ActionEvent& a) const;
};

AdanosKeys loadAdanosKeys(const Ini& settings);
std::string describeAction(const ActionEvent& a);

}  // namespace g3pad
