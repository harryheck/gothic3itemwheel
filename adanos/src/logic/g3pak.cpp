#include "logic/g3pak.h"

#include <windows.h>

#include <cstring>

#include "common/paths.h"
#include "miniz.h"

namespace g3pad {
namespace {

struct File {
  HANDLE h = INVALID_HANDLE_VALUE;
  explicit File(const std::wstring& p) {
    h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, nullptr);
  }
  ~File() {
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
  }
  bool ok() const { return h != INVALID_HANDLE_VALUE; }
  bool readAt(uint64_t at, void* buf, size_t n) const {
    LARGE_INTEGER li;
    li.QuadPart = static_cast<LONGLONG>(at);
    if (!SetFilePointerEx(h, li, nullptr, FILE_BEGIN)) return false;
    auto* p = static_cast<char*>(buf);
    while (n) {
      DWORD chunk = static_cast<DWORD>(n > (1u << 30) ? (1u << 30) : n), got = 0;
      if (!ReadFile(h, p, chunk, &got, nullptr) || !got) return false;
      p += got;
      n -= got;
    }
    return true;
  }
  uint64_t size() const {
    LARGE_INTEGER s{};
    GetFileSizeEx(h, &s);
    return static_cast<uint64_t>(s.QuadPart);
  }
};

struct Reader {
  const std::string& d;
  size_t pos = 0;
  bool bad = false;
  template <typename T>
  T get() {
    T v{};
    if (pos + sizeof(T) > d.size()) {
      bad = true;
      return v;
    }
    std::memcpy(&v, d.data() + pos, sizeof(T));
    pos += sizeof(T);
    return v;
  }
  std::string str() {  // u32 length, chars, NUL (no NUL when empty)
    const uint32_t n = get<uint32_t>();
    if (bad || n == 0) return {};
    if (pos + n + 1 > d.size() || n > 4096) {
      bad = true;
      return {};
    }
    std::string s(d.data() + pos, n);
    pos += n + 1;
    return s;
  }
};

bool readFolder(Reader& r, std::vector<PakEntry>& out, int depth) {
  if (depth > 64) return false;
  r.pos += 32;  // three file times and a reserved quadword
  r.get<uint32_t>();  // attributes
  r.str();
  const uint32_t folders = r.get<uint32_t>();
  if (r.bad || folders > 100000) return false;
  for (uint32_t i = 0; i < folders; ++i)
    if (!readFolder(r, out, depth + 1)) return false;
  const uint32_t files = r.get<uint32_t>();
  if (r.bad || files > 1000000) return false;
  for (uint32_t i = 0; i < files; ++i) {
    r.pos += 32;
    r.get<uint32_t>();
    PakEntry e;
    e.offset = r.get<uint64_t>();
    e.size = r.get<uint64_t>();
    e.unpacked = r.get<uint64_t>();
    e.encryption = r.get<uint32_t>();
    e.compression = r.get<uint32_t>();
    e.name = r.str();
    r.str();  // source path on the authoring machine
    if (r.bad) return false;
    out.push_back(std::move(e));
  }
  return true;
}

}  // namespace

bool G3Pak::open(const std::wstring& path) {
  path_ = path;
  entries_.clear();
  File f(path);
  if (!f.ok()) {
    error_ = "cannot open " + toUtf8(path);
    return false;
  }
  char hdr[48];
  if (!f.readAt(0, hdr, sizeof hdr) || std::memcmp(hdr + 4, "G3V0", 4) != 0) {
    error_ = "not a Gothic 3 archive: " + toUtf8(path);
    return false;
  }
  uint64_t root;
  std::memcpy(&root, hdr + 24, 8);
  const uint64_t total = f.size();
  if (root >= total || total - root > (256ull << 20)) {
    error_ = "bad directory offset in " + toUtf8(path);
    return false;
  }
  std::string dir(static_cast<size_t>(total - root), '\0');
  if (!f.readAt(root, dir.data(), dir.size())) {
    error_ = "cannot read the directory of " + toUtf8(path);
    return false;
  }
  Reader r{dir};
  std::vector<PakEntry> out;
  if (!readFolder(r, out, 0)) {
    error_ = "unexpected directory layout in " + toUtf8(path);
    return false;
  }
  entries_ = std::move(out);
  return !entries_.empty();
}

const PakEntry* G3Pak::find(std::string_view name) const {
  const std::string want = lower(std::string(name));
  const bool full = want.find('/') != std::string::npos;
  for (const auto& e : entries_) {
    const std::string n = lower(e.name);
    if (full ? n == want : n.size() >= want.size() && n.compare(n.size() - want.size(), want.size(), want) == 0 &&
                               (n.size() == want.size() || n[n.size() - want.size() - 1] == '/'))
      return &e;
  }
  return nullptr;
}

bool G3Pak::read(const PakEntry& e, std::string& out) const {
  if (e.encryption != 0 || e.size > (256ull << 20) || e.unpacked > (256ull << 20)) {
    error_ = "unsupported entry " + e.name;
    return false;
  }
  File f(path_);
  std::string raw(static_cast<size_t>(e.size), '\0');
  if (!f.ok() || !f.readAt(e.offset, raw.data(), raw.size())) {
    error_ = "cannot read " + e.name;
    return false;
  }
  if (e.compression == 0 || e.size == e.unpacked) {
    out = std::move(raw);
    return true;
  }
  out.assign(static_cast<size_t>(e.unpacked), '\0');
  mz_ulong got = static_cast<mz_ulong>(e.unpacked);
  const int rc = mz_uncompress(reinterpret_cast<unsigned char*>(out.data()), &got,
                               reinterpret_cast<const unsigned char*>(raw.data()), static_cast<mz_ulong>(raw.size()));
  if (rc != MZ_OK || got != e.unpacked) {
    error_ = "cannot inflate " + e.name + " (" + std::to_string(rc) + ")";
    return false;
  }
  return true;
}

}  // namespace g3pad
