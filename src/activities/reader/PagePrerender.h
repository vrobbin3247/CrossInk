#pragma once
#include <Logging.h>
#include <Memory.h>

#include <cstddef>
#include <cstdint>

namespace ReaderUtils {

// Everything the off-screen page was drawn from. All of it must still match.
struct PrerenderKey {
  int spine = -1;
  int page = -1;
  int pageCount = 0;
  int fontId = 0;
  int marginLeft = 0;
  int marginTop = 0;
  size_t clippings = 0;

  bool operator==(const PrerenderKey& other) const {
    return spine == other.spine && page == other.page && pageCount == other.pageCount && fontId == other.fontId &&
           marginLeft == other.marginLeft && marginTop == other.marginTop && clippings == other.clippings;
  }
};

// The page the next turn is most likely to show, drawn into PSRAM while the
// panel refreshes the current one. The B/W page lives here. Its two gray planes
// stay in the reader's DeferredGrayscalePlanes until the next render.
class PagePrerender {
 public:
  // The B/W buffer: one framebuffer (48 KB) of PSRAM, allocated on first use
  // and kept until the reader closes. nullptr when there is no room.
  uint8_t* buffer(const size_t bytes) {
    if (bytes_ == bytes) return bw_.get();
    ready_ = false;
    bw_.reset();
    bytes_ = 0;
    constexpr size_t PSRAM_RESERVE = 128 * 1024;
    const auto psram = byteHeapSnapshot(MemoryPool::Psram);
    if (psram.free < bytes + PSRAM_RESERVE || psram.largest < bytes) return nullptr;
    bw_ = makePsramByteBufferNoThrow(bytes);
    if (!bw_) {
      LOG_ERR("READER", "Page prerender allocation failed: bytes=%u", static_cast<unsigned>(bytes));
      return nullptr;
    }
    bytes_ = bytes;
    return bw_.get();
  }

  const uint8_t* data() const { return bw_.get(); }
  size_t bytes() const { return bytes_; }

  void store(const PrerenderKey& key) {
    key_ = key;
    ready_ = true;
  }

  // True when the stored page can stand in for this render. Every render takes
  // it, so it is used at most once. turnDirection is 0 for any repaint that is
  // not a page turn (a closed menu, a new clipping), which drops the page.
  bool take(const PrerenderKey& wanted, const int turnDirection) {
    const bool hit = ready_ && turnDirection != 0 && key_ == wanted;
    ready_ = false;
    return hit;
  }

  void drop() { ready_ = false; }

 private:
  HeapByteBuffer bw_;
  size_t bytes_ = 0;
  PrerenderKey key_;
  bool ready_ = false;
};

}  // namespace ReaderUtils
