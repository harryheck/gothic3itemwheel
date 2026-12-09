#include "logic/config.h"

#include <algorithm>
#include <cstdio>

#include "common/paths.h"
#include "logic/keys.h"
#include "logic/pad.h"

namespace g3pad {

WheelSettings readWheelSettings(const Ini& ini, std::vector<std::string>& notes) {
  WheelSettings s;
  WheelConfig& c = s.wheel;

  const std::string btn = trim(ini.get("Wheel", "Button", "LeftShoulder"));
  const int wheel = buttonFromName(btn);
  if (wheel < 0) notes.push_back("unknown wheel button '" + btn + "', using LeftShoulder");
  else c.wheelButton = wheel;
  const double hold = ini.getDouble("Wheel", "HoldTime", c.holdTime);
  if (hold < 0.1 || hold > 1.0) {
    char line[80];
    std::snprintf(line, sizeof line, "HoldTime %.2f outside 0.1-1.0, using %.2f", hold, c.holdTime);
    notes.push_back(line);
  } else {
    c.holdTime = hold;
  }

  // [Shortcuts]: when the section lists any button, exactly the listed buttons have actions.
  const auto shortcuts = ini.entries("Shortcuts");
  if (!shortcuts.empty()) {
    c.shortcut.fill(ActionEvent{});
    for (const auto& [key, value] : shortcuts) {
      const int button = buttonFromName(key);
      ActionEvent a;
      if (button < 0) notes.push_back("unknown button '" + key + "' in [Shortcuts]");
      else if (!parseAction(value, a)) notes.push_back("unknown action '" + value + "' for " + buttonName(button));
      else if (button == c.wheelButton && a.act != Act::None)
        notes.push_back(std::string(buttonName(button)) + " opens the wheel and cannot also be a shortcut");
      else c.shortcut[static_cast<size_t>(button)] = a;
    }
  }
  c.shortcut[static_cast<size_t>(c.wheelButton)] = {};

  // [Bar] Order: the row under the wheel, left to right; without the line, every shortcut.
  std::vector<int> order;
  const bool ordered = ini.has("Bar", "Order");
  if (ordered) {
    const std::string v = ini.get("Bar", "Order");
    size_t at = 0;
    while (at <= v.size()) {
      size_t end = v.find_first_of(",;", at);
      if (end == std::string::npos) end = v.size();
      const std::string token = trim(v.substr(at, end - at));
      ActionEvent a;
      if (!token.empty()) {
        if (!parseAction(token, a) || actionCode(a) < 0) {
          notes.push_back("unknown entry '" + token + "' in [Bar] Order");
        } else {
          order.push_back(actionCode(a));
          if (std::none_of(c.shortcut.begin(), c.shortcut.end(), [&](const ActionEvent& x) { return x == a; }))
            notes.push_back("[Bar] Order lists " + describeAction(a) + ", but no button has it in [Shortcuts]");
        }
      }
      at = end + 1;
    }
  }
  s.bar = shortcutRow(c, ordered ? &order : nullptr);

  std::string list;
  bool canClose = false;
  for (int k = 0; k < BtnCount; ++k) {
    const ActionEvent& a = c.shortcut[static_cast<size_t>(k)];
    if (a.act == Act::None) continue;
    canClose = canClose || a.act == Act::Close;
    list += std::string(list.empty() ? "" : ", ") + buttonName(k) + " " + describeAction(a);
  }
  notes.push_back("shortcuts " + (list.empty() ? std::string("none") : list));
  if (!canClose) notes.push_back("no button has Close; the open wheel closes only by letting go of its button");
  std::string row;
  for (const auto& e : s.bar) row += std::string(row.empty() ? "" : ", ") + buttonName(e.button);
  notes.push_back("bar " + (row.empty() ? std::string("hidden") : row));
  return s;
}

}  // namespace g3pad
