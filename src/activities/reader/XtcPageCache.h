#pragma once

#include <Logging.h>
#include <Memory.h>

#include <array>
#include <cstddef>
#include <cstdint>

// Raw XTC/XTCH page bitmaps held in PSRAM: the page on screen, the one read
// ahead and the one just left. A page is 48 KB (1-bit) or 96 KB (2-bit). The
// buffers are allocated on first use and freed with the reader. Boards without
// PSRAM get nullptr and read the card as the page is drawn.
class XtcPageCache {
 public:
  // The page's `bytes` of bitmap, read with load(page, buffer, bytes) unless
  // already held. load returns how many bytes it read. nullptr when there is no
  // PSRAM or the read falls short. The pointer lasts until the next get().
  template <typename Load>
  const uint8_t* get(const uint32_t page, const size_t bytes, Load&& load) {
    if (const Slot* held = find(page)) return held->data.get();
    Slot* slot = slotFor(page, bytes);
    if (!slot) return nullptr;
    slot->held = false;
    if (load(page, slot->data.get(), bytes) != bytes) return nullptr;
    slot->page = page;
    slot->held = true;
    return slot->data.get();
  }

  bool holds(const uint32_t page) const { return find(page) != nullptr; }

  void release() {
    for (Slot& slot : slots) {
      slot.data.reset();
      slot.held = false;
    }
  }

 private:
  struct Slot {
    HeapByteBuffer data;
    uint32_t page = 0;
    bool held = false;
  };

  const Slot* find(const uint32_t page) const {
    for (const Slot& slot : slots) {
      if (slot.held && slot.page == page) return &slot;
    }
    return nullptr;
  }

  // An empty buffer, a new one while there is room, else the one holding the
  // page furthest from the one wanted.
  Slot* slotFor(const uint32_t page, const size_t bytes) {
    for (Slot& slot : slots) {
      if (slot.data && !slot.held) return &slot;
    }
    for (Slot& slot : slots) {
      if (slot.data) continue;
      if (allocate(slot, bytes)) return &slot;
      break;
    }
    Slot* furthest = nullptr;
    uint32_t furthestDistance = 0;
    for (Slot& slot : slots) {
      if (!slot.data) continue;
      const uint32_t distance = slot.page > page ? slot.page - page : page - slot.page;
      if (!furthest || distance > furthestDistance) {
        furthest = &slot;
        furthestDistance = distance;
      }
    }
    return furthest;
  }

  static bool allocate(Slot& slot, const size_t bytes) {
    if (!psramHeapAvailable()) return false;
    constexpr size_t PSRAM_RESERVE = 128 * 1024;
    const auto psram = byteHeapSnapshot(MemoryPool::Psram);
    if (psram.free < bytes + PSRAM_RESERVE || psram.largest < bytes) return false;
    slot.data = makePsramByteBufferNoThrow(bytes);
    if (!slot.data) LOG_ERR("XTR", "Page cache allocation failed: bytes=%u", static_cast<unsigned>(bytes));
    return slot.data != nullptr;
  }

  std::array<Slot, 3> slots;
};
