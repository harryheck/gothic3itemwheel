#pragma once
#include <string>
#include <vector>

#include "common/ini.h"
#include "logic/wheel_logic.h"

namespace g3pad {

// The wheel's part of G3PadAdanos.ini: [Wheel] Button and HoldTime, [Shortcuts] and [Bar] Order.
struct WheelSettings {
  WheelConfig wheel;
  std::vector<RowEntry> bar;  // the shortcut row under the wheel, left to right
};

// Reads the wheel's settings. A value it cannot use is left at its default (or skipped) with a line in
// `notes`; after those come lines naming the shortcuts and the row in use, ready for the log.
WheelSettings readWheelSettings(const Ini& ini, std::vector<std::string>& notes);

}  // namespace g3pad
