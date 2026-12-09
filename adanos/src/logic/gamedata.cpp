#include "logic/gamedata.h"

#include <windows.h>
#include <objbase.h>

#include <algorithm>
#include <cstring>

#include "common/log.h"
#include "common/paths.h"
#include "json.hpp"
#include "logic/g3pak.h"

namespace g3pad {

// ---------------------------------------------------------------- string table

bool loadStringTable(const std::wstring& pakPath, std::u16string& text, std::string& error) {
  G3Pak pak;
  if (!pak.open(pakPath)) {
    error = pak.error();
    return false;
  }
  const PakEntry* e = pak.find("stringtable.ini");
  std::string raw;
  if (!e) {
    error = "no stringtable.ini in the archive";
    return false;
  }
  if (!pak.read(*e, raw) || raw.size() < 2) {
    error = pak.error();
    return false;
  }
  text.assign(raw.size() / 2, u'\0');
  std::memcpy(text.data(), raw.data(), text.size() * 2);
  if (!text.empty() && text[0] == 0xFEFF) text.erase(0, 1);
  return true;
}

namespace {
template <typename F>
void forEachLine(const std::u16string& text, F&& f) {
  size_t pos = 0;
  while (pos < text.size()) {
    size_t end = text.find(u'\n', pos);
    if (end == std::u16string::npos) end = text.size();
    size_t len = end - pos;
    if (len && text[pos + len - 1] == u'\r') --len;
    f(std::u16string_view(text).substr(pos, len));
    pos = end + 1;
  }
}
std::string narrow(std::u16string_view s) {
  std::string out;
  out.reserve(s.size());
  for (char16_t c : s) out.push_back(c < 128 ? static_cast<char>(c) : '?');
  return out;
}
}  // namespace

std::vector<std::string> parseLanguages(const std::u16string& text) {
  std::vector<std::string> langs;
  forEachLine(text, [&](std::u16string_view l) {
    if (!langs.empty() || l.substr(0, 10) != u"Languages=") return;
    std::string v = narrow(l.substr(10));
    size_t pos = 0;
    while (pos <= v.size()) {
      size_t end = v.find(';', pos);
      if (end == std::string::npos) end = v.size();
      langs.push_back(trim(v.substr(pos, end - pos)));
      pos = end + 1;
    }
  });
  return langs;
}

int languageIndex(const std::vector<std::string>& languages, std::string_view name) {
  static const std::pair<const char*, const char*> codes[] = {
      {"en", "english"}, {"it", "italian"}, {"fr", "french"}, {"de", "german"}, {"deutsch", "german"},
      {"es", "spanish"}, {"cs", "czech"},   {"hu", "hungarian"}, {"pl", "polish"}, {"polski", "polish"}, {"ru", "russian"}};
  std::string n = lower(trim(std::string(name)));
  for (const auto& [code, full] : codes)
    if (n == code) n = full;
  for (size_t i = 0; i < languages.size(); ++i)
    if (lower(languages[i]) == n) return static_cast<int>(i);
  return -1;
}

std::unordered_map<std::string, std::wstring> parseItemNames(const std::u16string& text, int lang) {
  std::unordered_map<std::string, std::wstring> names;
  if (lang < 0) lang = 0;
  forEachLine(text, [&](std::u16string_view l) {
    if (l.substr(0, 3) != u"FO_") return;
    size_t eq = l.find(u'=');
    if (eq == std::u16string_view::npos) return;
    std::string key = lower(narrow(l.substr(3, eq - 3)));
    std::u16string_view v = l.substr(eq + 1);
    std::vector<std::u16string_view> fields;
    size_t pos = 0;
    while (pos <= v.size()) {
      size_t end = v.find(u';', pos);
      if (end == std::u16string_view::npos) end = v.size();
      fields.push_back(v.substr(pos, end - pos));
      pos = end + 1;
    }
    size_t idx = static_cast<size_t>(lang) * 2;
    std::u16string_view pick = idx < fields.size() && !fields[idx].empty() ? fields[idx] : fields[0];
    if (pick.empty()) return;
    names[key] = trimW(std::wstring(pick.begin(), pick.end()));
  });
  return names;
}

std::wstring prettifyItemId(std::string_view id) {
  std::string s(id);
  if (s.rfind("It_", 0) == 0) s = s.substr(3);
  std::replace(s.begin(), s.end(), '_', ' ');
  return fromUtf8(s);
}

// ---------------------------------------------------------------- saves

SaveSlots parseSaveSlots(const std::string& json) {
  SaveSlots s;
  auto j = nlohmann::json::parse(json, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return s;
  if (auto t = j.find("saved_at"); t != j.end() && t->is_string()) s.savedAt = t->get<std::string>();
  if (auto inv = j.find("inventory"); inv != j.end() && inv->is_array()) {
    for (const auto& it : *inv) {
      if (!it.is_object()) continue;
      auto q = it.find("quick_slot");
      auto item = it.find("item");
      if (q == it.end() || item == it.end() || !q->is_number_integer() || !item->is_string()) continue;
      int k = q->get<int>();
      if (k >= 0 && k < 10) s.items[static_cast<size_t>(k)] = item->get<std::string>();
    }
  }
  s.ok = true;
  return s;
}

// ---------------------------------------------------------------- log

void LogTracker::reset() { *this = LogTracker(); }

void LogTracker::feed(std::string_view chunk) {
  partial_.append(chunk);
  size_t pos = 0;
  for (;;) {
    size_t end = partial_.find('\n', pos);
    if (end == std::string::npos) break;
    std::string_view l(partial_.data() + pos, end - pos);
    if (!l.empty() && l.back() == '\r') l.remove_suffix(1);
    line(l);
    pos = end + 1;
  }
  partial_.erase(0, pos);
}

void LogTracker::line(std::string_view l) {
  if (l.rfind("Quick slot ", 0) == 0) {
    size_t used = l.find(" used: ");
    if (used == std::string_view::npos) return;
    int n = std::atoi(std::string(l.substr(11, used - 11)).c_str());
    if (n == 0) n = 10;  // the tenth slot is logged by its key, 0
    if (n >= 1 && n <= 10) usedSince[static_cast<size_t>(n - 1)] = trim(std::string(l.substr(used + 7)));
    return;
  }
  // A world with the hero was built (new game) or restored (load): the hero's inventory is a new one.
  if (l.rfind("Game simulation: player", 0) == 0 || l.rfind("Save: restored ", 0) == 0 ||
      l.rfind("Save: loaded ", 0) == 0) {
    ++worldEvents;
    if (size_t k = l.find(" hero stacks"); k != std::string_view::npos) {
      size_t b = k;
      while (b > 0 && l[b - 1] >= '0' && l[b - 1] <= '9') --b;
      if (b < k) heroStacks = std::atoi(std::string(l.substr(b, k - b)).c_str());
    }
  }
  if (l.rfind("Languages: text ", 0) == 0) {
    std::string_view rest = l.substr(16);
    size_t end = rest.find_first_of(", ");
    textLanguage = std::string(rest.substr(0, end));
    return;
  }
  if (l.rfind("Game: ", 0) == 0) {
    std::string_view rest = l.substr(6);
    size_t end = rest.find(" (");
    gameDir = fromUtf8(trim(std::string(rest.substr(0, end))));
    return;
  }
  if (l.rfind("Display: ", 0) == 0) {
    exclusiveFullscreen = l.find("exclusive") != std::string_view::npos ? 1 : 0;
    return;
  }
  if (l.rfind("Interface: ", 0) == 0) {  // "... 52 textures, font Times New Roman (waited 172.95 ms)"
    size_t f = l.find(", font ");
    if (f == std::string_view::npos) return;
    std::string_view rest = l.substr(f + 7);
    std::string face = trim(std::string(rest.substr(0, rest.find(" ("))));
    if (!face.empty()) uiFont = fromUtf8(face);
    return;
  }
  size_t json = l.find(".json");
  if (json == std::string_view::npos) return;
  size_t drive = l.rfind(":\\", json);
  if (drive == std::string_view::npos || drive == 0) return;
  std::string path(l.substr(drive - 1, json + 5 - (drive - 1)));
  if (lower(path).find("\\saves\\") == std::string::npos) return;
  currentSave = fromUtf8(path);
  ++saveEvents;
  usedSince = {};
}

// ---------------------------------------------------------------- service

GameDataService::GameDataService() : wake_(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {}

GameDataService::~GameDataService() {
  stop();
  if (wake_) CloseHandle(wake_);
}

void GameDataService::enableLiveInventory(std::unique_ptr<MemoryView> memory) { mem_ = std::move(memory); }

void GameDataService::start(const Paths& paths, const std::string& languageOverride,
                            std::function<void(const GameSnapshot&)> onChange) {
  paths_ = paths;
  langOverride_ = lower(trim(languageOverride));
  onChange_ = std::move(onChange);
  stop_ = false;
  thread_ = std::thread([this] {
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);  // WIC decodes the icon atlases
    ULONG_PTR lo = 0, hi = 0;
    GetCurrentThreadStackLimits(&lo, &hi);
    dataStackLo_ = lo;
    dataStackHi_ = hi;
    while (!stop_) {
      pollOnce();
      // Live slots are read four times a second (and at once when poked); files once a second would do.
      WaitForSingleObject(wake_, mem_ ? 250 : 1000);
    }
    if (SUCCEEDED(co)) CoUninitialize();
  });
}

void GameDataService::stop() {
  stop_ = true;
  if (wake_) SetEvent(wake_);
  if (thread_.joinable()) thread_.join();
  if (finder_.joinable()) finder_.join();
}

void GameDataService::poke() {
  if (wake_) SetEvent(wake_);
}

// The hero's inventory in Adanos's memory. After every new game or load the list is a new one: it is
// searched for in the background (a few seconds, at low priority), then read through its header on
// every poll. Until it is found, and if it is ever lost, the slots come from the save and the log.
void GameDataService::pollLive(unsigned long long now) {
  if (!mem_) return;
  if (fists_.isNull()) {
    if (!images_.isOpen()) return;  // the templates come with the game's folder
    const auto& guids = images_.itemGuids();
    for (const auto& [g, id] : guids) itemGuid_.emplace(lower(id), g);
    auto it = itemGuid_.find("fist");
    if (it == itemGuid_.end()) {
      logf("Live inventory: off (%zu item templates, none for the fists)", guids.size());
      mem_.reset();
      return;
    }
    fists_ = it->second;
    logf("Live inventory: %zu item templates", guids.size());
  }
  if (tracker_.worldEvents != worldSeen_) {
    worldSeen_ = tracker_.worldEvents;
    header_ = 0;
    liveOk_ = false;
    readFails_ = 0;
    backoff_ = 0;
    nextSearch_ = now + 800;  // once the load has settled
  }
  if (worldSeen_ == 0) return;  // no game yet (title menu)
  if (const uint64_t h = header_) {
    LiveInventory inv;
    if (HeroInventoryReader(*mem_, fists_).read(h, inv)) {
      live_ = std::move(inv);
      liveOk_ = true;
      readFails_ = 0;
    } else if (++readFails_ >= 3) {
      logf("Live inventory: the hero's stacks are gone; searching again");
      header_ = 0;
      liveOk_ = false;
      readFails_ = 0;
      nextSearch_ = now + 500;
    }
    return;
  }
  if (!finding_ && now >= nextSearch_) startSearch(now);
}

void GameDataService::startSearch(unsigned long long now) {
  if (finder_.joinable()) finder_.join();  // finished: finding_ is false
  finding_ = true;
  backoff_ = std::clamp<unsigned long long>(backoff_ * 2, 15000, 60000);
  nextSearch_ = now + backoff_;  // if this one finds nothing
  const unsigned gen = worldSeen_;
  const int expected = tracker_.heroStacks;
  const Guid fists = fists_;
  finder_ = std::thread([this, gen, expected, fists] {
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
    const ULONGLONG t0 = GetTickCount64();
    HeroInventoryReader reader(*mem_, fists);
    if (mem_->ownProcess()) {  // the reads leave copies of the header on both threads' stacks
      ULONG_PTR lo = 0, hi = 0;
      GetCurrentThreadStackLimits(&lo, &hi);
      reader.skip(lo, hi);
      if (dataStackHi_) reader.skip(dataStackLo_, dataStackHi_);
    }
    const auto found = reader.locate(expected, &stop_);
    const double sec = static_cast<double>(GetTickCount64() - t0) / 1000.0;
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_END);
    if (!stop_) {
      if (found.header && gen == worldSeen_) {
        header_ = found.header;
        logf("Live inventory: the hero's %d stacks found in %.1f s (%.0f MiB searched)", found.stacks, sec,
             found.searchedMiB);
      } else if (!found.header) {
        const unsigned long long at = nextSearch_, t = GetTickCount64();
        logf("Live inventory: the hero's stacks not found (%.0f MiB searched in %.1f s, %d lists start with the "
             "fists); trying again in %llu s",
             found.searchedMiB, sec, found.candidates, at > t ? (at - t + 999) / 1000 : 0ull);
      }
    }
    finding_ = false;
    if (wake_) SetEvent(wake_);  // read it right away
  });
}

GameSnapshot GameDataService::snapshot() const {
  std::lock_guard lock(mx_);
  return snap_;
}

void GameDataService::readLog() {
  if (paths_.logFile.empty()) return;
  HANDLE h = CreateFileW(paths_.logFile.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return;
  LARGE_INTEGER size{};
  GetFileSizeEx(h, &size);
  const auto total = static_cast<unsigned long long>(size.QuadPart);
  if (total < logOffset_) {  // a new Adanos session started the log again
    logOffset_ = 0;
    tracker_.reset();
  }
  if (total > logOffset_) {
    LARGE_INTEGER at;
    at.QuadPart = static_cast<LONGLONG>(logOffset_);
    SetFilePointerEx(h, at, nullptr, FILE_BEGIN);
    std::string buf(static_cast<size_t>(std::min<unsigned long long>(total - logOffset_, 4ull << 20)), '\0');
    DWORD got = 0;
    if (ReadFile(h, buf.data(), static_cast<DWORD>(buf.size()), &got, nullptr) && got) {
      tracker_.feed(std::string_view(buf.data(), got));
      logOffset_ += got;
    }
  }
  CloseHandle(h);
}

void GameDataService::loadNames(const std::string& language, const std::wstring& gameDir) {
  namesLanguage_ = language;
  namesGameDir_ = gameDir;
  names_.clear();
  if (gameDir.empty()) return;
  std::u16string text;
  std::string err;
  if (!loadStringTable(gameDir + L"\\Data\\Strings.pak", text, err)) {
    logf("Item names: %s", err.c_str());
    return;
  }
  auto langs = parseLanguages(text);
  int idx = languageIndex(langs, language);
  names_ = parseItemNames(text, idx < 0 ? 0 : idx);
  logf("Item names: %zu names in %s from %s", names_.size(), idx < 0 ? "English (fallback)" : language.c_str(),
       toUtf8(gameDir).c_str());
}

void GameDataService::loadImages(const std::wstring& gameDir) {
  imagesGameDir_ = gameDir;
  art_ = HudArt{};
  if (gameDir.empty() || !images_.open(gameDir)) return;
  if (auto talk = images_.picture("g3_hud_view_talk_back.tga"); talk && talk->w > 40 && talk->h > 40)
    art_.marble = cropImage(*talk, 10, 10, talk->w - 10, talk->h - 10);  // marble without the gold frame
  art_.bar = images_.picture("g3_hud_view_quickslots_back.tga");
  if (auto c = images_.picture("g3_hud_icon_misc_compass.tga"); c && c->w >= 50 && c->h >= 50) art_.compass = c;
  // The needle is a four-pointed star; its north point, the fleur-de-lis and the spear under it, ends
  // where the smaller diagonal points begin (at 29% of the picture's height).
  if (auto n = images_.picture("g3_hud_icon_misc_compass_needle.tga"); n && n->w >= 50 && n->h >= 50)
    art_.needle = cropImage(*n, n->w * 38 / 100, 0, n->w * 62 / 100, n->h * 29 / 100);
  logf("HUD art: marble %s, compass %s, compass needle %s, quick-slot bar %s (%s)", art_.marble ? "found" : "missing",
       art_.compass ? "found" : "missing", art_.needle ? "found" : "missing", art_.bar ? "found" : "missing",
       art_.hud() ? "the wheel is drawn as the HUD's compass" : "the wheel uses its own drawing");
}

std::wstring GameDataService::newestSave() const {
  std::wstring best;
  FILETIME bestTime{};
  WIN32_FIND_DATAW fd;
  HANDLE f = FindFirstFileW((paths_.savesDir + L"\\*.json").c_str(), &fd);
  if (f == INVALID_HANDLE_VALUE) return best;
  do {
    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
    if (best.empty() || CompareFileTime(&fd.ftLastWriteTime, &bestTime) > 0) {
      best = paths_.savesDir + L"\\" + fd.cFileName;
      bestTime = fd.ftLastWriteTime;
    }
  } while (FindNextFileW(f, &fd));
  FindClose(f);
  return best;
}

static unsigned long long fileStamp(const std::wstring& path) {
  WIN32_FILE_ATTRIBUTE_DATA a;
  if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) return 0;
  return (static_cast<unsigned long long>(a.ftLastWriteTime.dwHighDateTime) << 32) | a.ftLastWriteTime.dwLowDateTime;
}

static std::wstring formatSaveTime(const std::string& savedAt) {
  if (savedAt.size() < 16) return fromUtf8(savedAt);
  SYSTEMTIME now;
  GetLocalTime(&now);
  char today[16];
  snprintf(today, sizeof today, "%04u-%02u-%02u", now.wYear, now.wMonth, now.wDay);
  std::string hm = savedAt.substr(11, 5);
  if (savedAt.compare(0, 10, today) == 0) return fromUtf8(hm);
  return fromUtf8(savedAt.substr(8, 2) + "." + savedAt.substr(5, 2) + ". " + hm);
}

bool GameDataService::pollOnce() {
  readLog();
  std::string lang = langOverride_.empty() || langOverride_ == "auto"
                         ? (tracker_.textLanguage.empty() ? std::string("English") : tracker_.textLanguage)
                         : langOverride_;
  std::wstring gameDir = !tracker_.gameDir.empty() ? tracker_.gameDir : paths_.gameDirHint;
  if (lower(lang) != lower(namesLanguage_) || gameDir != namesGameDir_) loadNames(lang, gameDir);
  if (gameDir != imagesGameDir_) loadImages(gameDir);

  std::wstring sp = !tracker_.currentSave.empty() ? tracker_.currentSave : newestSave();
  unsigned long long stamp = fileStamp(sp);
  if (sp != savePath_ || stamp != saveStamp_ || tracker_.saveEvents != saveEventsSeen_) {
    savePath_ = sp;
    saveStamp_ = stamp;
    saveEventsSeen_ = tracker_.saveEvents;
    std::string text;
    save_ = !sp.empty() && readFileBytes(sp, text) ? parseSaveSlots(text) : SaveSlots{};
    logf("Quick slots from %s: %s", sp.empty() ? "(no save)" : toUtf8(sp).c_str(), save_.ok ? "read" : "not readable");
  }

  pollLive(GetTickCount64());

  auto nameFor = [&](const std::string& item) -> std::wstring {
    auto it = names_.find(lower(item));
    return it != names_.end() ? it->second : prettifyItemId(item);
  };
  auto iconFor = [&](const std::string& item) {
    return images_.isOpen() ? images_.itemIcon(item) : std::shared_ptr<const Image>();
  };
  GameSnapshot s;
  s.live = mem_ && liveOk_;
  const auto* byGuid = s.live ? &images_.itemGuids() : nullptr;
  std::string liveLine;
  for (size_t i = 0; i < 10; ++i) {
    std::string item = !tracker_.usedSince[i].empty() ? tracker_.usedSince[i] : save_.items[i];
    int amount = 0;
    if (byGuid) {  // the running game: what the slot holds now
      const Guid& g = live_.slot[i];
      auto it = g.isNull() ? byGuid->end() : byGuid->find(g);
      if (g.isNull()) item.clear();
      else if (it != byGuid->end()) item = it->second;  // else an item we have no template for: as before
      amount = g.isNull() ? 0 : live_.amount[i];
      if (!item.empty()) liveLine += " " + std::to_string(i + 1) + "=" + item;
    }
    if (item.empty()) continue;
    s.slotNames[i] = nameFor(item);
    s.slotIcons[i] = iconFor(item);
    s.slotAmounts[i] = amount;
    s.slotEquipped[i] = byGuid && live_.equipped[i];
  }
  if (s.live && liveLine != liveLogged_) {
    liveLogged_ = liveLine;
    logf("Live quick slots:%s", liveLine.empty() ? " none" : liveLine.c_str());
  }
  s.saveTime = !s.live && save_.ok ? formatSaveTime(save_.savedAt) : std::wstring();
  const char* potions[3] = {"It_Potion_Health", "It_Potion_Mana", "It_Potion_Stamina"};
  for (int k = 0; k < 3; ++k) {
    s.potionNames[k] = nameFor(potions[k]);
    s.potionIcons[k] = iconFor(potions[k]);
    if (auto it = itemGuid_.find(lower(potions[k])); s.live && it != itemGuid_.end())
      s.potionAmounts[k] = live_.count(it->second);
  }
  s.art = art_;
  if (!tracker_.uiFont.empty()) s.uiFont = tracker_.uiFont;
  s.language = lang;
  s.gameDir = gameDir;
  s.exclusiveFullscreen = tracker_.exclusiveFullscreen;

  bool changed;
  {
    std::lock_guard lock(mx_);
    changed = !(s == snap_);
    snap_ = s;
  }
  if (changed && onChange_) onChange_(s);
  return changed;
}

}  // namespace g3pad
