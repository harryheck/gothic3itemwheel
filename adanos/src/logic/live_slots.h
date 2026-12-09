#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "logic/guid.h"

namespace g3pad {

// Read-only access to a process's memory: Adanos itself when the layer runs inside it, another
// process for the developer probe, or a fake for tests. Reads fail cleanly on memory that is not
// there (never an access violation).
class MemoryView {
 public:
  virtual ~MemoryView() = default;
  virtual bool read(uint64_t addr, void* out, size_t n) const = 0;
  // Committed, private, read-write regions; the callback returns false to stop.
  virtual void forEachRegion(const std::function<bool(uint64_t base, size_t size)>& f) const = 0;
  virtual bool ownProcess() const { return false; }  // true when this is our own process's memory
};

// A process's memory through ReadProcessMemory (GetCurrentProcess() for our own).
class ProcessMemory : public MemoryView {
 public:
  explicit ProcessMemory(void* process) : h_(process) {}
  bool read(uint64_t addr, void* out, size_t n) const override;
  void forEachRegion(const std::function<bool(uint64_t, size_t)>& f) const override;
  bool ownProcess() const override;

 private:
  void* h_;
};

// One stack of the hero's inventory as Adanos 1.0.7 keeps it: 40 bytes in a std::vector, in the order
// its saves list them (the first is always the fists). The quick slot is 0..9 (slot 1..10) or -1.
#pragma pack(push, 1)
struct HeroStack {
  Guid item;          // the item's template GUID (Templates.pak)
  int32_t zero;       // always 0
  int32_t amount;
  int32_t quality;    // flag bits
  int32_t equipSlot;  // 0 when not worn or held
  int32_t quickSlot;
  int32_t flags;      // 1 for learned perks
};
#pragma pack(pop)
static_assert(sizeof(HeroStack) == 40, "Adanos's stack record is 40 bytes");

struct LiveInventory {
  int stacks = 0;
  std::array<Guid, 10> slot{};     // per quick slot; null when the slot is empty
  std::array<int, 10> amount{};    // the stack's amount, 0 when empty
  std::array<bool, 10> equipped{};  // the stack is worn or held
  std::vector<std::pair<Guid, int>> items;  // every stack: item and amount
  int count(const Guid& g) const {
    int n = 0;
    for (const auto& [id, a] : items)
      if (id == g) n += a;
    return n;
  }
};

// Finds and reads the hero's inventory in Adanos's memory. Read-only: nothing in Adanos changes.
// locate() searches all of the process's heap for the stack list (seconds: run it in the
// background); read() then takes a fresh copy in microseconds through the list's header, which stays
// where it is while the list itself grows or moves.
class HeroInventoryReader {
 public:
  struct Found {
    uint64_t header = 0;  // address of the std::vector (begin, end, capacity); 0 when not found
    int stacks = 0;
    int candidates = 0;   // stack lists that started with the fists
    double searchedMiB = 0;
  };
  HeroInventoryReader(const MemoryView& mem, const Guid& fists) : mem_(mem), fists_(fists) {}
  // Leaves [lo, hi) out of the search: our own threads' stacks, which hold stale copies of the list's
  // header (a copy would point at a buffer Adanos has since freed, and look as good as the real one).
  void skip(uint64_t lo, uint64_t hi) { skip_.emplace_back(lo, hi); }
  // expectedStacks: the count Adanos logged at the last load, or -1. cancel: stops the search early.
  Found locate(int expectedStacks, const std::atomic<bool>* cancel) const;
  bool read(uint64_t header, LiveInventory& out) const;

 private:
  bool readList(uint64_t header, std::vector<HeroStack>& out) const;
  const MemoryView& mem_;
  Guid fists_;
  std::vector<std::pair<uint64_t, uint64_t>> skip_;
};

}  // namespace g3pad
