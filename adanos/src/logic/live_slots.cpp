#include "logic/live_slots.h"

#include <windows.h>

#include <algorithm>
#include <cstring>

namespace g3pad {

bool ProcessMemory::read(uint64_t addr, void* out, size_t n) const {
  if (n == 0) return true;
  SIZE_T got = 0;
  return ReadProcessMemory(static_cast<HANDLE>(h_), reinterpret_cast<LPCVOID>(addr), out, n, &got) && got == n;
}

void ProcessMemory::forEachRegion(const std::function<bool(uint64_t, size_t)>& f) const {
  MEMORY_BASIC_INFORMATION mbi;
  uint64_t addr = 0;
  while (VirtualQueryEx(static_cast<HANDLE>(h_), reinterpret_cast<LPCVOID>(addr), &mbi, sizeof mbi) == sizeof mbi) {
    const uint64_t base = reinterpret_cast<uint64_t>(mbi.BaseAddress);
    const uint64_t next = base + mbi.RegionSize;
    if (next <= addr) break;
    addr = next;
    // Heap memory only: committed, private, read-write and not a guard page.
    if (mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE && mbi.Protect == PAGE_READWRITE)
      if (!f(base, mbi.RegionSize)) break;
  }
}

bool ProcessMemory::ownProcess() const { return GetProcessId(static_cast<HANDLE>(h_)) == GetCurrentProcessId(); }

namespace {

constexpr size_t kChunk = 1u << 20;
constexpr size_t kOverlap = 64;
constexpr uint64_t kMaxStacks = 8192;

struct VecHeader {  // libc++'s std::vector: begin, end, end of capacity
  uint64_t begin, end, cap;
};

bool plausibleHeader(const VecHeader& h) {
  if (!h.begin || (h.begin & 7) || h.end <= h.begin || h.cap < h.end) return false;
  const uint64_t n = h.end - h.begin, c = h.cap - h.begin;
  return n % sizeof(HeroStack) == 0 && c % sizeof(HeroStack) == 0 && n / sizeof(HeroStack) <= kMaxStacks &&
         c / sizeof(HeroStack) <= 8 * kMaxStacks;
}

bool plausibleStack(const HeroStack& s) {
  return s.zero == 0 && s.amount >= 0 && s.amount <= 10000000 && s.quickSlot >= -1 && s.quickSlot <= 9 &&
         !s.item.isNull();
}

uint64_t load64(const uint8_t* p) {
  uint64_t v;
  std::memcpy(&v, p, 8);
  return v;
}

// Calls f(address, bytes, length) for every chunk of heap memory. Each chunk carries up to kOverlap
// bytes more, so a record that crosses into the next chunk is still whole; f looks only at offsets
// below `length`. Pages that vanish while being read come back as zeros. Returns MiB searched.
template <typename F>
double sweep(const MemoryView& mem, const std::vector<std::pair<uint64_t, uint64_t>>& skip,
             const std::atomic<bool>* cancel, F&& f) {
  // A buffer in a region of its own, which the sweep leaves out: it holds copies of what it read.
  auto* buf = static_cast<uint8_t*>(VirtualAlloc(nullptr, kChunk + kOverlap, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  if (!buf) return 0;
  const uint64_t own = reinterpret_cast<uint64_t>(buf);
  double bytes = 0;
  mem.forEachRegion([&](uint64_t base, size_t size) {
    if (cancel && *cancel) return false;
    if (own >= base && own < base + size) return true;
    for (const auto& [lo, hi] : skip)
      if (base < hi && base + size > lo) return true;
    if (size > (1ull << 30)) return true;  // no heap segment is that big; a mapped buffer
    for (size_t off = 0; off < size; off += kChunk) {
      if (cancel && *cancel) return false;
      const size_t len = std::min(kChunk, size - off);
      const size_t readLen = std::min(len + kOverlap, size - off);
      if (!mem.read(base + off, buf, readLen)) {
        for (size_t p = 0; p < readLen; p += 4096) {
          const size_t n = std::min<size_t>(4096, readLen - p);
          if (!mem.read(base + off + p, buf + p, n)) std::memset(buf + p, 0, n);
        }
      }
      f(base + off, buf, len, readLen);
      bytes += static_cast<double>(len);
    }
    return true;
  });
  VirtualFree(buf, 0, MEM_RELEASE);
  return bytes / 1048576.0;
}

}  // namespace

bool HeroInventoryReader::readList(uint64_t header, std::vector<HeroStack>& out) const {
  VecHeader h{};
  if (!mem_.read(header, &h, sizeof h) || !plausibleHeader(h)) return false;
  const size_t n = static_cast<size_t>((h.end - h.begin) / sizeof(HeroStack));
  out.resize(n);
  if (!mem_.read(h.begin, out.data(), n * sizeof(HeroStack))) return false;
  if (!(out[0].item == fists_)) return false;  // the hero's list starts with the fists
  for (const auto& s : out)
    if (!plausibleStack(s)) return false;
  VecHeader again{};  // unchanged while we read: not caught halfway through a change
  return mem_.read(header, &again, sizeof again) && std::memcmp(&h, &again, sizeof h) == 0;
}

bool HeroInventoryReader::read(uint64_t header, LiveInventory& out) const {
  std::vector<HeroStack> list;
  if (!readList(header, list) && !readList(header, list)) return false;
  LiveInventory inv;
  inv.stacks = static_cast<int>(list.size());
  inv.items.reserve(list.size());
  for (const auto& s : list) {
    inv.items.emplace_back(s.item, s.amount);
    if (s.quickSlot >= 0 && s.quickSlot <= 9 && inv.slot[static_cast<size_t>(s.quickSlot)].isNull()) {
      inv.slot[static_cast<size_t>(s.quickSlot)] = s.item;
      inv.amount[static_cast<size_t>(s.quickSlot)] = s.amount;
      inv.equipped[static_cast<size_t>(s.quickSlot)] = s.equipSlot != 0;
    }
  }
  out = std::move(inv);
  return true;
}

HeroInventoryReader::Found HeroInventoryReader::locate(int expectedStacks, const std::atomic<bool>* cancel) const {
  Found res;
  if (fists_.isNull()) return res;
  // 1. Stack lists: the fists' GUID at the start of a 16-byte aligned record, followed by stacks.
  std::vector<uint64_t> begins;
  const uint64_t lo = load64(fists_.b), hi = load64(fists_.b + 8);
  res.searchedMiB = sweep(mem_, skip_, cancel, [&](uint64_t addr, const uint8_t* d, size_t len, size_t readLen) {
    for (size_t o = 0; o < len && o + 16 <= readLen; o += 16) {
      if (load64(d + o) != lo || load64(d + o + 8) != hi) continue;
      HeroStack s[3];
      if (begins.size() < 256 && mem_.read(addr + o, s, sizeof s) && plausibleStack(s[0]) && plausibleStack(s[1]) &&
          plausibleStack(s[2]))
        begins.push_back(addr + o);
    }
  });
  if (begins.empty() || (cancel && *cancel)) return res;
  res.candidates = static_cast<int>(begins.size());
  std::sort(begins.begin(), begins.end());

  // 2. The std::vector that owns one: a pointer to its first record, then end and capacity.
  struct Cand {
    uint64_t header;
    int stacks;
    bool slots;
  };
  std::vector<Cand> cands;
  const uint64_t minB = begins.front(), maxB = begins.back();
  sweep(mem_, skip_, cancel, [&](uint64_t addr, const uint8_t* d, size_t len, size_t readLen) {
    for (size_t o = 0; o < len && o + sizeof(VecHeader) <= readLen; o += 8) {
      const uint64_t q = load64(d + o);
      if (q < minB || q > maxB || !std::binary_search(begins.begin(), begins.end(), q)) continue;
      VecHeader h;
      std::memcpy(&h, d + o, sizeof h);
      std::vector<HeroStack> list;
      if (!plausibleHeader(h) || cands.size() >= 64 || !readList(addr + o, list)) continue;
      const bool slots = std::any_of(list.begin(), list.end(), [](const HeroStack& s) { return s.quickSlot >= 0; });
      cands.push_back({addr + o, static_cast<int>(list.size()), slots});
    }
  });
  if (cands.empty()) return res;
  // Several lists start with the fists (other characters may too): the hero's has Adanos's count
  // from the load, quick slots, and the most stacks.
  auto score = [&](const Cand& c) {
    return (c.stacks == expectedStacks ? 1000000 : 0) + (c.slots ? 100000 : 0) + c.stacks;
  };
  const Cand& best = *std::max_element(cands.begin(), cands.end(), [&](const Cand& a, const Cand& b) { return score(a) < score(b); });
  res.header = best.header;
  res.stacks = best.stacks;
  return res;
}

}  // namespace g3pad
