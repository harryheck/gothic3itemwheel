#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "logic/g3pak.h"
#include "logic/guid.h"

namespace g3pad {

// A decoded picture: 32-bit premultiplied BGRA, rows top to bottom.
struct Image {
  int w = 0, h = 0;
  std::vector<uint8_t> px;
};

// Where a GUI picture lives: an atlas in gui.pak and a rectangle in it.
struct AtlasRef {
  std::string atlas;  // "g3_hud_it_alchemy_00.dds"
  int l = 0, t = 0, r = 0, b = 0;
};

// Gothic 3's image library (Library.pak/g3.igl): source picture name (lower-case file name, e.g.
// "it_potion_health.tga") -> atlas and rectangle. These are the pictures Adanos draws its HUD with.
std::unordered_map<std::string, AtlasRef> parseImageLibrary(const std::string& igl);

// The icon a template names in its "Texture" property ("IT_Torch.tga"), or "" if none.
std::string templateIcon(const std::string& tple);

// The GUID of the item a template describes, the one Adanos keeps in the hero's inventory. A template
// file holds two entities, a reference and the item, each written as "3E 00 00 00 <GUID> 00 00 00 00";
// the item's is the last.
bool templateGuid(const std::string& tple, Guid& out);

// Item icons and HUD pictures from the player's own Gothic 3 data. Not thread-safe: one owner.
class ImageLibrary {
 public:
  bool open(const std::wstring& gameDir);  // reads directories and the image library; cheap
  bool isOpen() const { return !refs_.empty(); }
  std::shared_ptr<const Image> picture(const std::string& name);  // "g3_hud_view_quickslots_back.tga"
  std::shared_ptr<const Image> itemIcon(const std::string& itemId);  // "It_Potion_Health"
  std::string iconNameFor(const std::string& itemId);               // lower-case picture name, "" if unknown
  // Item id ("It_Torch_Burning") for each item template's GUID; read from Templates.pak on first use.
  const std::unordered_map<Guid, std::string, GuidHash>& itemGuids();

 private:
  std::shared_ptr<const Image> atlas(const std::string& name);
  void indexTemplates();

  G3Pak gui_, templates_;
  std::unordered_map<std::string, AtlasRef> refs_;
  std::unordered_map<std::string, std::shared_ptr<const Image>> atlases_, pictures_;
  std::unordered_map<std::string, std::string> itemIcons_;  // lower item id -> picture name
  std::unordered_map<std::string, size_t> templateIndex_;   // lower item id -> template entry
  std::vector<std::pair<size_t, std::string>> itemTemplates_;  // every item template: entry, item id
  bool templatesIndexed_ = false;
  std::unordered_map<Guid, std::string, GuidHash> guids_;
  bool guidsRead_ = false;
};

// Decodes a DDS (or any WIC-readable) file in memory. COM must be initialised on this thread.
std::shared_ptr<Image> decodeImage(const std::string& bytes);
std::shared_ptr<Image> cropImage(const Image& src, int l, int t, int r, int b);

}  // namespace g3pad
