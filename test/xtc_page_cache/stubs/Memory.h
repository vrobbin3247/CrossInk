#pragma once
// The parts of lib/Memory that XtcPageCache uses, with a PSRAM the test controls.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>

struct HeapByteBufferDeleter {
  void operator()(uint8_t* ptr) const { std::free(ptr); }
};
using HeapByteBuffer = std::unique_ptr<uint8_t[], HeapByteBufferDeleter>;

inline bool testPsramPresent = true;
inline int testPsramBuffersLeft = 100;

inline bool psramHeapAvailable() { return testPsramPresent; }
inline HeapByteBuffer makePsramByteBufferNoThrow(const size_t count) {
  if (testPsramBuffersLeft <= 0) return {};
  testPsramBuffersLeft--;
  return HeapByteBuffer(static_cast<uint8_t*>(std::malloc(count)));
}

enum class MemoryPool : uint8_t { None, Internal, Psram };
struct ByteHeapSnapshot {
  size_t total;
  size_t free;
  size_t largest;
};
inline ByteHeapSnapshot byteHeapSnapshot(MemoryPool) { return {SIZE_MAX, SIZE_MAX, SIZE_MAX}; }
