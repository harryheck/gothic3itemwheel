#pragma once
#include <array>
#include <string_view>
#include <vector>

#include "logic/pad.h"

namespace g3pad {

enum class Act { None, UseSlot, HealthPotion, ManaPotion, StaminaPotion, Close };

struct ActionEvent {
  Act act = Act::None;
  int slot = -1;  // 0..9 for UseSlot (slot 1..10)
  bool operator==(const ActionEvent&) const = default;
};

// An action by its name in the INI: HealthPotion (or Health), ManaPotion (Mana), StaminaPotion (Stamina),
// Slot1 .. Slot10 (a quick slot, used directly), Close, or None (also empty). False if unknown.
bool parseAction(std::string_view name, ActionEvent& out);
// The action as a short code, as the overlay shows it: 0..9 a quick slot, 10..12 the health, mana and
// stamina potion, 13 close; -1 for none.
int actionCode(const ActionEvent& a);
constexpr int kCodeClose = 13;

struct WheelConfig {
  int wheelButton = LeftShoulder;
  double holdTime = 0.2;          // seconds before a held wheel button opens the wheel
  double tapPulse = 0.05;         // how long a passed-on tap is held for Adanos
  double selectThreshold = 0.5;   // stick deflection that highlights a slot
  double sectorHysteresis = 6.0;  // degrees past a slot's edge before the next one takes over
  double stickRelease = 0.25;     // a latched stick counts as centred below this
  double stickGrace = 0.2;        // a stick still pushed this long after the wheel closes is the player's again
  double triggerRelease = 0.10;   // a latched trigger counts as released below this
  // Per button, while the wheel button is held: an action fires on press (the button never reaches
  // Adanos); Close closes the open wheel without using anything. A D-pad direction with an action no
  // longer steps through the wheel.
  std::array<ActionEvent, BtnCount> shortcut{};
  WheelConfig();
};

// One entry of the shortcut row under the wheel: a button and its action's code.
struct RowEntry {
  int button = -1;
  int code = -1;
  bool operator==(const RowEntry&) const = default;
};
// The row for c's shortcuts: the actions in `order` (codes) that some button has, each shown with the
// first such button; with no order, every action a button has: potions, quick slots, then Close.
std::vector<RowEntry> shortcutRow(const WheelConfig& c, const std::vector<int>* order);

enum class WheelMode { Idle, Pending, Open, Dismissed };

struct WheelView {
  bool visible = false;
  int highlight = -1;
  int pointer = -1;  // direction of the selecting stick in whole degrees (0 = up, clockwise); -1 at rest
  bool operator==(const WheelView&) const = default;
};

struct StepOut {
  PadSnapshot pad;                   // what Adanos should see
  std::vector<ActionEvent> actions;  // keys to send
  WheelView view;
};

// Slot index (0 = slot 1 at the top, clockwise) for a stick position, or -1 below the threshold.
int sectorFromStick(int x, int y, double threshold);
// Stick direction in whole degrees (0 = up, clockwise), or -1 below the threshold.
int degreesFromStick(int x, int y, double threshold);

// Pure state machine: physical pad in, virtual pad and actions out. No SDL, no Win32.
class WheelLogic {
 public:
  explicit WheelLogic(const WheelConfig& cfg = WheelConfig()) : cfg_(cfg) {}
  StepOut step(const PadSnapshot& phys, double now);
  WheelMode mode() const { return mode_; }
  int highlight() const { return highlight_; }
  const WheelConfig& config() const { return cfg_; }

 private:
  bool edge(const PadSnapshot& p, int b) const { return p.b[b] && !prev_.b[b]; }
  int stickSector(int x, int y) const;
  void fireShortcuts(const PadSnapshot& p, StepOut& o);
  bool closePressed(const PadSnapshot& p) const;
  bool steps(const PadSnapshot& p, int dpad) const;  // a D-pad press that moves the selection
  void closeWheel(const PadSnapshot& p, double now);
  void applyLatches(const PadSnapshot& p, PadSnapshot& out, double now);

  WheelConfig cfg_;
  WheelMode mode_ = WheelMode::Idle;
  PadSnapshot prev_;
  double t0_ = 0;
  bool chord_ = false;
  int highlight_ = -1;
  int pointer_ = -1;
  int tapFrames_ = 0;
  double tapUntil_ = -1;
  std::array<bool, BtnCount> latchBtn_{};
  bool latchStick_[2] = {false, false};
  double latchStickUntil_[2] = {0, 0};
  bool latchTrigger_[2] = {false, false};
};

}  // namespace g3pad
