#include "audio/ui_sounds.h"

#include <windows.h>
#include <xaudio2.h>

#include <algorithm>
#include <cstdlib>
#include <vector>

#include "common/ini.h"
#include "common/log.h"
#include "logic/g3pak.h"

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

namespace g3pad {
namespace {

const char* const kFiles[] = {"gui/GUI_Open.ogg", "gui/GUI_SelChange.ogg", "gui/GUI_Close.ogg",
                              "inventory/sfx_inv_click_01.ogg", "inventory/sfx_inv_deny_01.ogg"};
const float kGain[] = {0.8f, 0.7f, 0.8f, 0.75f, 0.8f};  // relative loudness, so that no cue stands out
constexpr int kVoicesPerClip = 3;                       // quick repeats overlap instead of cutting off

struct Clip {
  WAVEFORMATEX fmt{};
  std::vector<short> pcm;
  IXAudio2SourceVoice* voices[kVoicesPerClip] = {};
  int next = 0;
};

}  // namespace

struct UiSounds::Impl {
  IXAudio2* xa = nullptr;
  IXAudio2MasteringVoice* master = nullptr;
  Clip clips[static_cast<int>(UiSound::Count)];
  ~Impl() {
    for (auto& c : clips)
      for (auto*& v : c.voices)
        if (v) v->DestroyVoice(), v = nullptr;
    if (master) master->DestroyVoice();
    if (xa) xa->Release();
  }
};

UiSounds::UiSounds() : p_(std::make_unique<Impl>()) {}
UiSounds::~UiSounds() {
  std::lock_guard lock(mx_);
  p_.reset();
}

bool UiSounds::load(const std::wstring& gameDir) {
  G3Pak pak;
  if (!pak.open(gameDir + L"\\Data\\Sound.pak")) {
    logf("Sounds: %s", pak.error().c_str());
    return false;
  }
  auto impl = std::make_unique<Impl>();
  if (FAILED(XAudio2Create(&impl->xa, 0, XAUDIO2_DEFAULT_PROCESSOR)) ||
      FAILED(impl->xa->CreateMasteringVoice(&impl->master))) {
    logf("Sounds: no audio device (XAudio2)");
    return false;
  }
  int ok = 0;
  for (int i = 0; i < static_cast<int>(UiSound::Count); ++i) {
    const PakEntry* e = pak.find(kFiles[i]);
    std::string bytes;
    if (!e || !pak.read(*e, bytes)) continue;
    int channels = 0, rate = 0;
    short* out = nullptr;
    const int frames = stb_vorbis_decode_memory(reinterpret_cast<const unsigned char*>(bytes.data()),
                                                static_cast<int>(bytes.size()), &channels, &rate, &out);
    if (frames <= 0 || !out || channels < 1 || channels > 2) {
      free(out);
      continue;
    }
    Clip& c = impl->clips[i];
    c.pcm.assign(out, out + static_cast<size_t>(frames) * channels);
    free(out);
    c.fmt.wFormatTag = WAVE_FORMAT_PCM;
    c.fmt.nChannels = static_cast<WORD>(channels);
    c.fmt.nSamplesPerSec = static_cast<DWORD>(rate);
    c.fmt.wBitsPerSample = 16;
    c.fmt.nBlockAlign = static_cast<WORD>(channels * 2);
    c.fmt.nAvgBytesPerSec = c.fmt.nSamplesPerSec * c.fmt.nBlockAlign;
    bool voices = true;
    for (auto*& v : c.voices) voices = voices && SUCCEEDED(impl->xa->CreateSourceVoice(&v, &c.fmt));
    if (!voices) {
      c.pcm.clear();
      continue;
    }
    ++ok;
  }
  logf("Sounds: %d of %d Gothic 3 interface sounds ready", ok, static_cast<int>(UiSound::Count));
  if (ok == 0) return false;
  std::lock_guard lock(mx_);
  p_ = std::move(impl);
  loaded_ = true;
  return true;
}

void UiSounds::close() {
  loaded_ = false;
  std::lock_guard lock(mx_);
  p_.reset();
}

void UiSounds::setVolume(float v) { volume_ = std::clamp(v, 0.f, 1.f); }

void UiSounds::play(UiSound s) {
  if (!enabled_ || !loaded_ || volume_ <= 0.f) return;
  std::lock_guard lock(mx_);
  if (!p_) return;
  Clip& c = p_->clips[static_cast<int>(s)];
  if (c.pcm.empty()) return;
  IXAudio2SourceVoice* v = c.voices[c.next];
  c.next = (c.next + 1) % kVoicesPerClip;
  if (!v) return;
  v->Stop();
  v->FlushSourceBuffers();
  XAUDIO2_BUFFER b{};
  b.AudioBytes = static_cast<UINT32>(c.pcm.size() * sizeof(short));
  b.pAudioData = reinterpret_cast<const BYTE*>(c.pcm.data());
  b.Flags = XAUDIO2_END_OF_STREAM;
  if (FAILED(v->SubmitSourceBuffer(&b))) return;
  v->SetVolume(volume_ * kGain[static_cast<int>(s)]);
  v->Start();
}

double UiSounds::seconds(UiSound s) const {
  if (!p_) return 0;
  const Clip& c = p_->clips[static_cast<int>(s)];
  return c.pcm.empty() ? 0 : static_cast<double>(c.pcm.size()) / c.fmt.nChannels / c.fmt.nSamplesPerSec;
}

float adanosEffectsVolume(const std::wstring& settingsIni) {
  Ini ini;
  if (!ini.load(settingsIni)) return 1.f;
  const double master = ini.getDouble("Audio", "master-volume", 1.0);
  const double effects = ini.getDouble("Audio", "effects-volume", 1.0);
  return static_cast<float>(std::clamp(master * effects, 0.0, 1.0));
}

}  // namespace g3pad
