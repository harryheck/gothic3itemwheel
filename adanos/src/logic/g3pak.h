#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace g3pad {

// Read-only access to a Gothic 3 archive (G3V0 .pak, as shipped with Community Patch 1.75.14).
// Layout: 48-byte header (magic "G3V0" at 4, directory offset at 24); the directory is a tree of
// folders, each with its sub-folders then its files; a file record carries its offset, stored size,
// unpacked size, encryption, compression (0 none, 1/2 zlib) and name.
struct PakEntry {
  std::string name;  // full path inside the archive, '/'-separated, e.g. "icons/compiled/x.dds"
  uint64_t offset = 0, size = 0, unpacked = 0;
  uint32_t compression = 0, encryption = 0;
};

class G3Pak {
 public:
  bool open(const std::wstring& path);
  bool isOpen() const { return !entries_.empty(); }
  const std::vector<PakEntry>& entries() const { return entries_; }
  const PakEntry* find(std::string_view name) const;  // case-insensitive, full path or file name
  bool read(const PakEntry& e, std::string& out) const;
  const std::string& error() const { return error_; }

 private:
  std::wstring path_;
  std::vector<PakEntry> entries_;
  mutable std::string error_;
};

}  // namespace g3pad
