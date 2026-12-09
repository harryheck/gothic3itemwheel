#pragma once
#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

#include "logic/g3images.h"
#include "logic/live_slots.h"

namespace g3pad {

// ---- Gothic 3 string table (Data\Strings.pak, file stringtable.ini, UTF-16LE) ----
bool loadStringTable(const std::wstring& pakPath, std::u16string& text, std::string& error);
std::vector<std::string> parseLanguages(const std::u16string& text);            // [LocAdmin_Languages]
int languageIndex(const std::vector<std::string>& languages, std::string_view name);  // -1 if unknown
std::unordered_map<std::string, std::wstring> parseItemNames(const std::u16string& text, int lang);  // FO_ rows
std::wstring prettifyItemId(std::string_view id);  // "It_Potion_Health" -> "Potion Health"

// ---- Adanos save (Documents\Adanos\Saves\*.json) ----
struct SaveSlots {
  bool ok = false;
  std::array<std::string, 10> items;  // item id per quick slot, empty if none
  std::string savedAt;                // "2026-12-05 14:46:35"
};
SaveSlots parseSaveSlots(const std::string& json);

// ---- Adanos log (%LOCALAPPDATA%\Adanos\Logs\viewer.log) ----
class LogTracker {
 public:
  void feed(std::string_view chunk);  // complete lines are processed, the rest is kept
  void reset();
  std::wstring currentSave;           // last save file the log named (written or loaded)
  unsigned saveEvents = 0;            // counts lines naming a save
  std::array<std::string, 10> usedSince{};  // "Quick slot N used: X" after the current save
  std::string textLanguage;           // "English", from "Languages: text English, ..."
  std::wstring gameDir;               // from "Game: <dir> (..."
  int exclusiveFullscreen = -1;       // -1 unknown, 0 no, 1 yes (from "Display: ...")
  std::wstring uiFont;                // from "Interface: ... font Times New Roman (waited ..."
  unsigned worldEvents = 0;           // counts lines that build or restore the hero (new game, load)
  int heroStacks = -1;                // from "Save: restored ..., 210 hero stacks"

 private:
  void line(std::string_view l);
  std::string partial_;
};

// ---- Background service: keeps slot names current ----
// Pictures from Gothic 3's HUD that the wheel is drawn with (null when the game data is unreadable).
struct HudArt {
  std::shared_ptr<const Image> marble;    // teal marble from the dialog panels, without its frame
  // With these the wheel is drawn as the HUD's compass (else in its own plainer look): the compass,
  // whose metal the frame is shaded with, the compass needle's north point (its fleur-de-lis), the
  // wheel's pointer, and the quick-slot bar's gold capsule, for the shortcut row.
  std::shared_ptr<const Image> compass, needle, bar;
  bool hud() const { return marble && compass && needle && bar; }
  bool operator==(const HudArt&) const = default;
};

struct GameSnapshot {
  std::array<std::wstring, 10> slotNames;  // empty when unknown
  std::array<std::shared_ptr<const Image>, 10> slotIcons;  // the icon Adanos shows; null if unknown
  std::array<int, 10> slotAmounts{};       // how many the slot's stack holds; 0 when unknown or empty
  std::array<bool, 10> slotEquipped{};     // the slot's item is worn or held (live only)
  bool live = false;                       // slots read from the running game, not from a save
  std::wstring saveTime;                   // "14:46" (or with date when not today); empty when live
  std::wstring potionNames[3];             // health, mana, stamina
  std::shared_ptr<const Image> potionIcons[3];
  int potionAmounts[3] = {-1, -1, -1};     // how many the hero carries; -1 when unknown
  HudArt art;
  std::wstring uiFont = L"Times New Roman";  // Adanos's interface font, from its log
  std::string language = "English";
  std::wstring gameDir;                    // Gothic 3's folder, empty while unknown
  int exclusiveFullscreen = -1;
  bool operator==(const GameSnapshot&) const = default;
};

class GameDataService {
 public:
  struct Paths {
    std::wstring adanosDir;    // folder of adanos.exe
    std::wstring logFile;      // viewer.log
    std::wstring savesDir;     // Documents\Adanos\Saves
    std::wstring gameDirHint;  // Gothic 3 folder if known
  };
  GameDataService();
  ~GameDataService();
  // Inside Adanos: read the quick slots from the running game (see HeroInventoryReader), so the wheel
  // is right the moment the player changes them. Call before start().
  void enableLiveInventory(std::unique_ptr<MemoryView> memory);
  void start(const Paths& paths, const std::string& languageOverride,
             std::function<void(const GameSnapshot&)> onChange);
  void stop();
  void poke();      // the wheel may open soon: refresh now instead of at the next tick
  bool pollOnce();  // returns true if the snapshot changed; used by the thread and tests
  GameSnapshot snapshot() const;
  bool liveFound() const { return header_ != 0; }

 private:
  void readLog();
  void loadNames(const std::string& language, const std::wstring& gameDir);
  void loadImages(const std::wstring& gameDir);
  std::wstring newestSave() const;
  void pollLive(unsigned long long now);
  void startSearch(unsigned long long now);

  Paths paths_;
  std::string langOverride_;
  std::function<void(const GameSnapshot&)> onChange_;
  std::thread thread_;
  std::atomic<bool> stop_{false};
  void* wake_ = nullptr;  // event: poke()
  mutable std::mutex mx_;

  // Live inventory (only with enableLiveInventory).
  std::unique_ptr<MemoryView> mem_;
  std::thread finder_;
  std::atomic<bool> finding_{false};
  std::atomic<uint64_t> header_{0};
  std::atomic<unsigned long long> nextSearch_{0};
  unsigned long long backoff_ = 0;
  std::atomic<unsigned> worldSeen_{0};
  int readFails_ = 0;
  bool liveOk_ = false;
  LiveInventory live_;
  std::string liveLogged_;
  Guid fists_{};
  std::atomic<uint64_t> dataStackLo_{0}, dataStackHi_{0};  // the data thread's stack
  std::unordered_map<std::string, Guid> itemGuid_;  // lower item id -> template GUID

  LogTracker tracker_;
  unsigned long long logOffset_ = 0;
  std::string namesLanguage_;
  std::wstring namesGameDir_ = L"?";
  std::unordered_map<std::string, std::wstring> names_;
  ImageLibrary images_;
  std::wstring imagesGameDir_ = L"?";
  HudArt art_;
  std::wstring savePath_;
  unsigned long long saveStamp_ = 0;
  unsigned saveEventsSeen_ = ~0u;
  SaveSlots save_;
  GameSnapshot snap_;
};

}  // namespace g3pad
