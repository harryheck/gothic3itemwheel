#include "logic/keys.h"

#include <cstdlib>

#include "common/ini.h"
#include "common/paths.h"

namespace g3pad {

KeyCode parseKeyToken(std::string_view token) {
  KeyCode k;
  std::string t = lower(trim(std::string(token)));
  k.binding = t;
  if (t.size() < 2 || t[0] != 'k') return k;
  char* end = nullptr;
  unsigned long v = std::strtoul(t.c_str() + 1, &end, 16);
  if (*end != '\0' || v == 0 || v > 0x1FF) return k;
  k.extended = v >= 0x100;
  k.scan = static_cast<uint16_t>(v & 0xFF);
  k.valid = k.scan != 0;
  return k;
}

KeyCode parseKeyBinding(std::string_view value) {
  std::string v(value);
  KeyCode first;
  first.binding = trim(v);
  size_t pos = 0;
  while (pos < v.size()) {
    size_t end = v.find_first_of(" \t", pos);
    if (end == std::string::npos) end = v.size();
    if (end > pos) {
      KeyCode k = parseKeyToken(std::string_view(v).substr(pos, end - pos));
      if (k.valid) {
        k.binding = first.binding;
        return k;
      }
    }
    pos = end + 1;
  }
  return first;
}

AdanosKeys loadAdanosKeys(const Ini& s) {
  AdanosKeys k;
  for (int i = 0; i < 10; ++i) k.slot[i] = parseKeyBinding(s.get("Keys", "key-quick-slot-" + std::to_string(i + 1)));
  k.health = parseKeyBinding(s.get("Keys", "key-health-potion"));
  k.mana = parseKeyBinding(s.get("Keys", "key-mana-potion"));
  k.stamina = parseKeyBinding(s.get("Keys", "key-stamina-potion"));
  return k;
}

const KeyCode& AdanosKeys::forAction(const ActionEvent& a) const {
  static const KeyCode none;
  switch (a.act) {
    case Act::UseSlot: return a.slot >= 0 && a.slot < 10 ? slot[a.slot] : none;
    case Act::HealthPotion: return health;
    case Act::ManaPotion: return mana;
    case Act::StaminaPotion: return stamina;
    default: return none;
  }
}

std::string describeAction(const ActionEvent& a) {
  switch (a.act) {
    case Act::UseSlot: return "quick slot " + std::to_string(a.slot + 1);
    case Act::HealthPotion: return "health potion";
    case Act::ManaPotion: return "mana potion";
    case Act::StaminaPotion: return "stamina potion";
    case Act::Close: return "close";
    default: return "nothing";
  }
}

}  // namespace g3pad
