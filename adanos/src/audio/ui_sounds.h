#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <string>

namespace g3pad {

enum class UiSound { Open, Select, Close, Use, Deny, Count };

// Gothic 3's own interface sounds (Data\Sound.pak: gui/GUI_Open, gui/GUI_SelChange, gui/GUI_Close,
// inventory/sfx_inv_click_01, inventory/sfx_inv_deny_01), decoded from the player's installation and
// played through XAudio2 at Adanos's effects volume. Thread-safe; play() never blocks on loading.
class UiSounds {
 public:
  UiSounds();
  ~UiSounds();
  bool load(const std::wstring& gameDir);  // call once, off the game's thread; COM must be initialised
  void setVolume(float v);                 // 0..1 (Adanos master x effects volume)
  void setEnabled(bool on) { enabled_ = on; }
  void play(UiSound s);
  void close();  // releases the audio engine; call before the module unloads
  bool loaded() const { return loaded_; }
  double seconds(UiSound s) const;  // length of a clip, 0 if missing (tests)

 private:
  struct Impl;
  std::unique_ptr<Impl> p_;
  std::mutex mx_;
  std::atomic<bool> loaded_{false};
  std::atomic<bool> enabled_{true};
  std::atomic<float> volume_{1.f};
};

// Adanos's effects volume (Documents\Adanos\Settings.ini, [Audio] master-volume x effects-volume), 1 if unknown.
float adanosEffectsVolume(const std::wstring& settingsIni);

}  // namespace g3pad
