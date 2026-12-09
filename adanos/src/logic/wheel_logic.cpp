#include "logic/wheel_logic.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "common/paths.h"

namespace g3pad {

WheelConfig::WheelConfig() {
  shortcut[West] = {Act::HealthPotion};
  shortcut[North] = {Act::ManaPotion};
  shortcut[South] = {Act::StaminaPotion};
  shortcut[East] = {Act::Close};
}

bool parseAction(std::string_view name, ActionEvent& out) {
  std::string s = lower(trim(std::string(name)));
  s.erase(std::remove(s.begin(), s.end(), ' '), s.end());
  out = {};
  if (s.empty() || s == "none") return true;
  if (s == "healthpotion" || s == "health") out.act = Act::HealthPotion;
  else if (s == "manapotion" || s == "mana") out.act = Act::ManaPotion;
  else if (s == "staminapotion" || s == "stamina" || s == "endurance") out.act = Act::StaminaPotion;
  else if (s == "close") out.act = Act::Close;
  else {
    for (const char* prefix : {"quickslot", "slot"})
      if (s.rfind(prefix, 0) == 0) {
        const std::string n = s.substr(std::char_traits<char>::length(prefix));
        if (n.empty() || n.size() > 2 || !std::all_of(n.begin(), n.end(), [](char ch) { return ch >= '0' && ch <= '9'; }))
          return false;
        const int k = std::stoi(n);
        if (k < 1 || k > 10) return false;
        out = {Act::UseSlot, k - 1};
        return true;
      }
    return false;
  }
  return true;
}

int actionCode(const ActionEvent& a) {
  switch (a.act) {
    case Act::UseSlot: return a.slot >= 0 && a.slot < 10 ? a.slot : -1;
    case Act::HealthPotion: return 10;
    case Act::ManaPotion: return 11;
    case Act::StaminaPotion: return 12;
    case Act::Close: return kCodeClose;
    default: return -1;
  }
}

std::vector<RowEntry> shortcutRow(const WheelConfig& c, const std::vector<int>* order) {
  std::vector<int> codes;
  if (order) {
    codes = *order;
  } else {
    codes = {10, 11, 12};
    for (int i = 0; i < 10; ++i) codes.push_back(i);
    codes.push_back(kCodeClose);
  }
  std::vector<RowEntry> row;
  for (int code : codes) {
    if (code < 0 || std::any_of(row.begin(), row.end(), [&](const RowEntry& e) { return e.code == code; })) continue;
    for (int b = 0; b < BtnCount; ++b)
      if (b != c.wheelButton && actionCode(c.shortcut[static_cast<size_t>(b)]) == code) {
        row.push_back({b, code});
        break;
      }
  }
  return row;
}

namespace {
double stickDegrees(int x, int y, double threshold) {
  const double fx = x / 32767.0, fy = y / 32767.0;
  if (std::sqrt(fx * fx + fy * fy) < threshold) return -1;
  double deg = std::atan2(fx, -fy) * 180.0 / 3.14159265358979323846;  // 0 = up, 90 = right
  if (deg < 0) deg += 360.0;
  return deg;
}
}  // namespace

int sectorFromStick(int x, int y, double threshold) {
  const double deg = stickDegrees(x, y, threshold);
  return deg < 0 ? -1 : static_cast<int>(std::floor((deg + 18.0) / 36.0)) % 10;
}

int degreesFromStick(int x, int y, double threshold) {
  const double deg = stickDegrees(x, y, threshold);
  return deg < 0 ? -1 : static_cast<int>(std::lround(deg)) % 360;
}

// The slot a stick points at. A thumb resting on the line between two slots must not flicker between
// them (each change clicks and ticks): the highlighted slot holds until the stick is a few degrees
// past its edge.
int WheelLogic::stickSector(int x, int y) const {
  const double deg = stickDegrees(x, y, cfg_.selectThreshold);
  if (deg < 0) return -1;
  if (highlight_ >= 0) {
    const double off = std::fabs(std::fmod(deg - highlight_ * 36.0 + 540.0, 360.0) - 180.0);
    if (off <= 18.0 + cfg_.sectorHysteresis) return highlight_;
  }
  return static_cast<int>(std::floor((deg + 18.0) / 36.0)) % 10;
}

void WheelLogic::fireShortcuts(const PadSnapshot& p, StepOut& o) {
  for (int b = 0; b < BtnCount; ++b) {
    const ActionEvent& a = cfg_.shortcut[static_cast<size_t>(b)];
    if (b == cfg_.wheelButton || a.act == Act::None || a.act == Act::Close || !edge(p, b)) continue;
    o.actions.push_back(a);
    chord_ = true;
    latchBtn_[b] = true;  // the shortcut button itself never reaches Adanos
  }
}

bool WheelLogic::closePressed(const PadSnapshot& p) const {
  for (int b = 0; b < BtnCount; ++b)
    if (b != cfg_.wheelButton && cfg_.shortcut[static_cast<size_t>(b)].act == Act::Close && edge(p, b)) return true;
  return false;
}

bool WheelLogic::steps(const PadSnapshot& p, int dpad) const {
  return dpad != cfg_.wheelButton && cfg_.shortcut[static_cast<size_t>(dpad)].act == Act::None && edge(p, dpad);
}

// Whatever is still held as the wheel closes is kept from Adanos: buttons and triggers until released,
// sticks until centred or for a short grace. The grace swallows the flick that picked the slot (the
// thumb leaves the stick a moment after the wheel button), but a stick still pushed after it is the
// player walking or looking on purpose, so it passes again.
void WheelLogic::closeWheel(const PadSnapshot& p, double now) {
  mode_ = WheelMode::Idle;
  for (int b = 0; b < BtnCount; ++b)
    if (p.b[b]) latchBtn_[b] = true;
  auto mag = [](int16_t x, int16_t y) { return std::sqrt((x / 32767.0) * (x / 32767.0) + (y / 32767.0) * (y / 32767.0)); };
  const int sx[2] = {LeftX, RightX}, sy[2] = {LeftY, RightY};
  for (int i = 0; i < 2; ++i)
    if (mag(p.a[sx[i]], p.a[sy[i]]) >= cfg_.stickRelease) {
      latchStick_[i] = true;
      latchStickUntil_[i] = now + cfg_.stickGrace;
    }
  if (p.a[LeftTrigger] / 32767.0 >= cfg_.triggerRelease) latchTrigger_[0] = true;
  if (p.a[RightTrigger] / 32767.0 >= cfg_.triggerRelease) latchTrigger_[1] = true;
}

void WheelLogic::applyLatches(const PadSnapshot& p, PadSnapshot& out, double now) {
  for (int b = 0; b < BtnCount; ++b) {
    if (!latchBtn_[b]) continue;
    if (!p.b[b]) latchBtn_[b] = false;
    else out.b[b] = false;
  }
  auto mag = [](int16_t x, int16_t y) { return std::sqrt((x / 32767.0) * (x / 32767.0) + (y / 32767.0) * (y / 32767.0)); };
  const int sx[2] = {LeftX, RightX}, sy[2] = {LeftY, RightY}, tr[2] = {LeftTrigger, RightTrigger};
  for (int i = 0; i < 2; ++i) {
    if (latchStick_[i]) {
      if (mag(p.a[sx[i]], p.a[sy[i]]) < cfg_.stickRelease || now >= latchStickUntil_[i]) latchStick_[i] = false;
      else out.a[sx[i]] = out.a[sy[i]] = 0;
    }
    if (latchTrigger_[i]) {
      if (p.a[tr[i]] / 32767.0 < cfg_.triggerRelease) latchTrigger_[i] = false;
      else out.a[tr[i]] = 0;
    }
  }
}

StepOut WheelLogic::step(const PadSnapshot& p, double now) {
  StepOut o;
  const int W = cfg_.wheelButton;

  switch (mode_) {
    case WheelMode::Idle:
      if (edge(p, W)) {
        mode_ = WheelMode::Pending;
        t0_ = now;
        chord_ = false;
        fireShortcuts(p, o);  // wheel button and shortcut pressed in the same frame
      }
      break;
    case WheelMode::Pending:
      fireShortcuts(p, o);
      if (!p.b[W]) {
        if (!chord_) {
          tapFrames_ = 2;
          tapUntil_ = now + cfg_.tapPulse;
        }
        mode_ = WheelMode::Idle;
      } else if (now - t0_ >= cfg_.holdTime) {
        mode_ = WheelMode::Open;
        highlight_ = -1;
        pointer_ = -1;
      }
      break;
    case WheelMode::Open: {
      fireShortcuts(p, o);
      if (closePressed(p)) {
        mode_ = WheelMode::Dismissed;
        break;
      }
      if (steps(p, DpadRight) || steps(p, DpadDown)) highlight_ = highlight_ < 0 ? 0 : (highlight_ + 1) % 10;
      if (steps(p, DpadLeft) || steps(p, DpadUp)) highlight_ = highlight_ < 0 ? 9 : (highlight_ + 9) % 10;
      pointer_ = -1;
      int s = stickSector(p.a[LeftX], p.a[LeftY]);
      if (s >= 0) {
        highlight_ = s;
        pointer_ = degreesFromStick(p.a[LeftX], p.a[LeftY], cfg_.selectThreshold);
      }
      s = stickSector(p.a[RightX], p.a[RightY]);
      if (s >= 0) {
        highlight_ = s;
        pointer_ = degreesFromStick(p.a[RightX], p.a[RightY], cfg_.selectThreshold);
      }
      if (!p.b[W]) {
        if (highlight_ >= 0) o.actions.push_back({Act::UseSlot, highlight_});
        closeWheel(p, now);
      }
      break;
    }
    case WheelMode::Dismissed:
      if (!p.b[W]) closeWheel(p, now);
      break;
  }

  if (mode_ == WheelMode::Open || mode_ == WheelMode::Dismissed) {
    o.pad = PadSnapshot{};  // Adanos sees the pad at rest
  } else {
    o.pad = p;
    o.pad.b[W] = false;
    if (tapFrames_ > 0 || now < tapUntil_) {
      o.pad.b[W] = true;
      if (tapFrames_ > 0) --tapFrames_;
    }
    applyLatches(p, o.pad, now);
  }
  o.view.visible = mode_ == WheelMode::Open;
  o.view.highlight = o.view.visible ? highlight_ : -1;
  o.view.pointer = o.view.visible ? pointer_ : -1;
  prev_ = p;
  return o;
}

}  // namespace g3pad
