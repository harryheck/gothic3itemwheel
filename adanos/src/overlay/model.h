#pragma once
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "logic/gamedata.h"
#include "logic/pad.h"
#include "logic/wheel_logic.h"

namespace g3pad {

// The language of the wheel's own words ("Choose a slot", "Close"); item names come from the game.
enum class UiLang { English, German, Polish };

// The game's text language ("German", "de", "Polski", ...) as the wheel's own language; English otherwise.
inline UiLang uiLanguage(std::string_view language) {
  std::string l(language);
  for (char& ch : l) ch = (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
  if (l == "german" || l == "de" || l == "deutsch") return UiLang::German;
  if (l == "polish" || l == "pl" || l == "polski") return UiLang::Polish;
  return UiLang::English;
}

// Everything the wheel overlay draws. Filled by the layer, read by the overlay thread.
struct OverlayModel {
  bool visible = false;
  int highlight = -1;                       // 0..9, -1 none
  int pointer = -1;                         // stick direction in degrees (0 = up, clockwise); -1 at rest
  std::array<std::wstring, 10> slotNames;   // empty: item unknown
  std::array<std::shared_ptr<const Image>, 10> slotIcons;  // Gothic 3 item icons; null: draw the name
  std::array<bool, 10> slotBound{};         // Adanos has a keyboard key for the slot
  std::array<int, 10> slotAmounts{};        // stack size shown on the icon when above 1; 0 unknown
  std::array<bool, 10> slotEquipped{};      // worn or held: the cell is blue, as in Gothic 3's HUD
  bool live = false;                        // slots are the running game's (no "as of save" line)
  std::wstring potionNames[3];              // health, mana, stamina
  std::shared_ptr<const Image> potionIcons[3];
  int potionAmounts[3] = {-1, -1, -1};      // how many the hero carries; -1 unknown
  bool potionBound[3] = {false, false, false};
  // The shortcut row under the wheel, left to right (codes as actionCode: quick slot, potion, close).
  std::vector<RowEntry> bar = {{West, 10}, {North, 11}, {South, 12}, {East, kCodeClose}};
  int wheelButton = LeftShoulder;
  std::wstring saveTime;                    // "14:46"; empty: no save known
  HudArt art;                               // Gothic 3 HUD pictures; null: plain fills
  std::wstring fontFace = L"Times New Roman";  // Adanos's interface font
  PadStyle style = PadStyle::Xbox;
  UiLang lang = UiLang::English;
  float size = 1.0f;                        // wheel size factor from the INI
  int flash = -1;                           // just used, as actionCode: 0..9 a quick slot, 10..12 a potion
  unsigned long long flashTick = 0;         // GetTickCount64() when it was used
};

}  // namespace g3pad
