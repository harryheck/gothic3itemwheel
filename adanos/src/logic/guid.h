#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace g3pad {

// A Gothic 3 GUID as stored in templates and in Adanos's memory: 16 bytes, compared as bytes.
struct Guid {
  uint8_t b[16]{};
  bool operator==(const Guid& o) const { return std::memcmp(b, o.b, 16) == 0; }
  bool isNull() const {
    for (uint8_t x : b)
      if (x) return false;
    return true;
  }
  std::string hex() const {
    static const char* d = "0123456789abcdef";
    std::string s(32, '0');
    for (int i = 0; i < 16; ++i) {
      s[2 * i] = d[b[i] >> 4];
      s[2 * i + 1] = d[b[i] & 15];
    }
    return s;
  }
  static bool fromHex(std::string_view s, Guid& out) {
    if (s.size() != 32) return false;
    auto nib = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    for (int i = 0; i < 16; ++i) {
      const int hi = nib(s[2 * i]), lo = nib(s[2 * i + 1]);
      if (hi < 0 || lo < 0) return false;
      out.b[i] = static_cast<uint8_t>(hi << 4 | lo);
    }
    return true;
  }
};

struct GuidHash {
  size_t operator()(const Guid& g) const {
    uint64_t a, c;
    std::memcpy(&a, g.b, 8);
    std::memcpy(&c, g.b + 8, 8);
    return static_cast<size_t>(a ^ (c * 0x9E3779B97F4A7C15ull));
  }
};

}  // namespace g3pad
