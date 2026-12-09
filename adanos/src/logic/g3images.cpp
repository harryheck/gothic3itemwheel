#include "logic/g3images.h"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>

#include "common/log.h"
#include "common/paths.h"

using Microsoft::WRL::ComPtr;

namespace g3pad {

std::unordered_map<std::string, AtlasRef> parseImageLibrary(const std::string& d) {
  // "GENOMFLE", u16 version, u32 offset of the string table. The table: 0xDEADBEEF, u8, u32 count,
  // then u16-length strings. Before it, each picture is a record: u16 source-name string, u16 atlas
  // string, then left, top, right, bottom as u32 pixels.
  std::unordered_map<std::string, AtlasRef> out;
  auto u16at = [&](size_t p) { uint16_t v; std::memcpy(&v, d.data() + p, 2); return v; };
  auto u32at = [&](size_t p) { uint32_t v; std::memcpy(&v, d.data() + p, 4); return v; };
  if (d.size() < 32 || d.compare(0, 8, "GENOMFLE") != 0) return out;
  const size_t soff = u32at(10);
  if (soff + 9 > d.size() || u32at(soff) != 0xDEADBEEFu) return out;
  const uint32_t n = u32at(soff + 5);
  std::vector<std::string> strs;
  strs.reserve(n);
  size_t pos = soff + 9;
  for (uint32_t i = 0; i < n; ++i) {
    if (pos + 2 > d.size()) return out;
    const uint16_t len = u16at(pos);
    if (pos + 2 + len > d.size()) return out;
    strs.emplace_back(d.data() + pos + 2, len);
    pos += 2 + len;
  }
  auto endsWith = [](const std::string& s, const char* suf) {
    const size_t k = std::strlen(suf);
    return s.size() >= k && lower(s.substr(s.size() - k)) == suf;
  };
  auto baseName = [](std::string s) {
    std::replace(s.begin(), s.end(), '\\', '/');
    return lower(s.substr(s.find_last_of('/') + 1));
  };
  for (size_t p = 14; p + 20 <= soff; ++p) {
    const uint16_t a = u16at(p), b = u16at(p + 2);
    if (a >= n || b >= n || !endsWith(strs[a], ".tga") || !endsWith(strs[b], ".dds")) continue;
    AtlasRef r;
    r.l = static_cast<int>(u32at(p + 4));
    r.t = static_cast<int>(u32at(p + 8));
    r.r = static_cast<int>(u32at(p + 12));
    r.b = static_cast<int>(u32at(p + 16));
    if (r.l < 0 || r.t < 0 || r.r <= r.l || r.b <= r.t || r.r > 4096 || r.b > 4096) continue;
    r.atlas = baseName(strs[b]);
    out.emplace(baseName(strs[a]), std::move(r));
  }
  return out;
}

std::string templateIcon(const std::string& t) {
  // u16 7, "Texture", u16 8, "bCString" (split literals: "\x00b" would be read as one hex escape)
  static const std::string key = std::string("\x07\x00" "Texture" "\x08\x00" "bCString", 19);
  size_t p = t.find(key);
  while (p != std::string::npos) {
    const size_t at = p + key.size();
    if (at + 2 <= t.size()) {
      uint16_t len;
      std::memcpy(&len, t.data() + at, 2);
      if (len > 4 && len < 200 && at + 2 + len <= t.size()) {
        std::string s = t.substr(at + 2, len);
        if (lower(s.substr(s.size() - 4)) == ".tga") return s;
      }
    }
    p = t.find(key, p + 1);
  }
  return {};
}

bool templateGuid(const std::string& t, Guid& out) {
  static const char key[6] = {0, 0, 0x3E, 0, 0, 0};
  bool found = false;
  for (size_t p = t.find(std::string_view(key, 6)); p != std::string::npos; p = t.find(std::string_view(key, 6), p + 1)) {
    const size_t g = p + 6;
    if (g + 20 > t.size() || t.compare(g + 16, 4, std::string_view("\0\0\0\0", 4)) != 0) continue;
    Guid id;
    std::memcpy(id.b, t.data() + g, 16);
    if (id.isNull()) continue;
    out = id;
    found = true;
  }
  return found;
}

std::shared_ptr<Image> decodeImage(const std::string& bytes) {
  ComPtr<IWICImagingFactory> wic;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return nullptr;
  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapDecoder> dec;
  ComPtr<IWICBitmapFrameDecode> frame;
  ComPtr<IWICBitmapSource> conv;
  if (FAILED(wic->CreateStream(&stream)) ||
      FAILED(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data())),
                                          static_cast<DWORD>(bytes.size()))) ||
      FAILED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &dec)) ||
      FAILED(dec->GetFrame(0, &frame)) ||
      FAILED(WICConvertBitmapSource(GUID_WICPixelFormat32bppPBGRA, frame.Get(), &conv)))
    return nullptr;
  UINT w = 0, h = 0;
  conv->GetSize(&w, &h);
  if (!w || !h || w > 8192 || h > 8192) return nullptr;
  auto img = std::make_shared<Image>();
  img->w = static_cast<int>(w);
  img->h = static_cast<int>(h);
  img->px.resize(static_cast<size_t>(w) * h * 4);
  if (FAILED(conv->CopyPixels(nullptr, w * 4, static_cast<UINT>(img->px.size()), img->px.data()))) return nullptr;
  return img;
}

std::shared_ptr<Image> cropImage(const Image& src, int l, int t, int r, int b) {
  l = std::clamp(l, 0, src.w);
  r = std::clamp(r, l, src.w);
  t = std::clamp(t, 0, src.h);
  b = std::clamp(b, t, src.h);
  if (r <= l || b <= t) return nullptr;
  auto img = std::make_shared<Image>();
  img->w = r - l;
  img->h = b - t;
  img->px.resize(static_cast<size_t>(img->w) * img->h * 4);
  for (int y = 0; y < img->h; ++y)
    std::memcpy(img->px.data() + static_cast<size_t>(y) * img->w * 4,
                src.px.data() + (static_cast<size_t>(t + y) * src.w + l) * 4, static_cast<size_t>(img->w) * 4);
  return img;
}

bool ImageLibrary::open(const std::wstring& gameDir) {
  refs_.clear();
  atlases_.clear();
  pictures_.clear();
  itemIcons_.clear();
  templateIndex_.clear();
  itemTemplates_.clear();
  templatesIndexed_ = false;
  guids_.clear();
  guidsRead_ = false;
  G3Pak lib;
  std::string igl;
  const PakEntry* e = nullptr;
  if (!lib.open(gameDir + L"\\Data\\Library.pak") || !(e = lib.find("g3.igl")) || !lib.read(*e, igl)) {
    logf("Item icons: cannot read Library.pak/g3.igl (%s)", lib.error().c_str());
    return false;
  }
  if (!gui_.open(gameDir + L"\\Data\\gui.pak")) {
    logf("Item icons: %s", gui_.error().c_str());
    return false;
  }
  if (!templates_.open(gameDir + L"\\Data\\Templates.pak")) logf("Item icons: %s", templates_.error().c_str());
  refs_ = parseImageLibrary(igl);
  logf("Item icons: %zu pictures in Gothic 3's image library", refs_.size());
  return !refs_.empty();
}

std::shared_ptr<const Image> ImageLibrary::atlas(const std::string& name) {
  if (auto it = atlases_.find(name); it != atlases_.end()) return it->second;
  std::shared_ptr<const Image> img;
  std::string bytes;
  if (const PakEntry* e = gui_.find(name); e && gui_.read(*e, bytes)) img = decodeImage(bytes);
  if (!img) logf("Item icons: cannot decode %s", name.c_str());
  atlases_[name] = img;
  return img;
}

std::shared_ptr<const Image> ImageLibrary::picture(const std::string& name) {
  const std::string key = lower(name);
  if (auto it = pictures_.find(key); it != pictures_.end()) return it->second;
  std::shared_ptr<const Image> img;
  if (auto r = refs_.find(key); r != refs_.end())
    if (auto a = atlas(r->second.atlas)) img = cropImage(*a, r->second.l, r->second.t, r->second.r, r->second.b);
  pictures_[key] = img;
  return img;
}

// Item templates are named "<Group>_<ItemId>.tple", and every group has a "<Group>.lrtpl" next to
// them. Group names contain underscores too ("_Weapons_Bows_World_Arrow" is item "Arrow", while
// "Written_Story_It_Book_Arrow" is item "It_Book_Arrow"), so the id is what follows the longest
// group name that prefixes the file name.
void ImageLibrary::indexTemplates() {
  if (templatesIndexed_) return;
  templatesIndexed_ = true;
  auto baseName = [](const std::string& n) {
    const size_t slash = n.rfind('/');
    return slash == std::string::npos ? n : n.substr(slash + 1);
  };
  std::vector<std::string> groups;
  const auto& entries = templates_.entries();
  for (const auto& e : entries) {
    const std::string n = lower(e.name);
    if (n.rfind("items/", 0) == 0 && n.size() > 6 && n.compare(n.size() - 6, 6, ".lrtpl") == 0) {
      std::string b = baseName(n);
      groups.push_back(b.substr(0, b.size() - 6));
    }
  }
  for (size_t i = 0; i < entries.size(); ++i) {
    const std::string n = lower(entries[i].name);
    if (n.rfind("items/", 0) != 0 || n.find("z_testitems") != std::string::npos || n.size() <= 5 ||
        n.compare(n.size() - 5, 5, ".tple") != 0)
      continue;
    const std::string b = baseName(n).substr(0, baseName(n).size() - 5);
    size_t best = 0;
    for (const auto& g : groups)
      if (g.size() > best && b.size() > g.size() + 1 && b.compare(0, g.size(), g) == 0 && b[g.size()] == '_')
        best = g.size();
    if (best == 0) continue;
    templateIndex_.emplace(b.substr(best + 1), i);  // first one wins, like the folder order in the archive
    const std::string orig = baseName(entries[i].name);  // the id as the file spells it
    itemTemplates_.emplace_back(i, orig.substr(best + 1, b.size() - best - 1));
  }
}

const std::unordered_map<Guid, std::string, GuidHash>& ImageLibrary::itemGuids() {
  if (guidsRead_) return guids_;
  guidsRead_ = true;
  indexTemplates();
  std::string t;
  for (const auto& [entry, id] : itemTemplates_) {
    Guid g;
    if (templates_.read(templates_.entries()[entry], t) && templateGuid(t, g)) guids_.emplace(g, id);
  }
  return guids_;
}

std::string ImageLibrary::iconNameFor(const std::string& itemId) {
  const std::string id = lower(itemId);
  if (id.empty()) return {};
  if (auto it = itemIcons_.find(id); it != itemIcons_.end()) return it->second;
  std::string icon;
  indexTemplates();
  if (auto it = templateIndex_.find(id); it != templateIndex_.end()) {
    std::string t;
    if (templates_.read(templates_.entries()[it->second], t)) icon = lower(templateIcon(t));
  }
  if (icon.empty() || !refs_.count(icon)) {
    const std::string guess = id + ".tga";  // most items are named like their icon
    icon = refs_.count(guess) ? guess : std::string();
  }
  itemIcons_[id] = icon;
  return icon;
}

std::shared_ptr<const Image> ImageLibrary::itemIcon(const std::string& itemId) {
  const std::string name = iconNameFor(itemId);
  return name.empty() ? nullptr : picture(name);
}

}  // namespace g3pad
