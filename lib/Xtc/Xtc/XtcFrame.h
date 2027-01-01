/**
 * XtcFrame.h
 *
 * Copies a full-screen 480x800 XTC/XTCH page into an 800x480 framebuffer shown
 * in portrait, a byte at a time. The framebuffer holds 100 bytes a row, MSB
 * first, with 1 for white.
 */

#pragma once

#include <cstddef>
#include <cstdint>

namespace xtc {

constexpr uint16_t FRAME_PAGE_WIDTH = 480;
constexpr uint16_t FRAME_PAGE_HEIGHT = 800;
constexpr uint16_t FRAME_PANEL_WIDTH = 800;
constexpr uint16_t FRAME_PANEL_HEIGHT = 480;
constexpr size_t FRAME_BYTES = FRAME_PANEL_WIDTH / 8 * FRAME_PANEL_HEIGHT;

// The three frames a 2-bit page is shown with.
enum class XthPass : uint8_t { Base, Lsb, Msb };

// Applies bytes [offset, offset + size) of an XTH page to the frame. Its two
// planes are stored column by column from the right, which is already the order
// of the framebuffer's rows. Chunks must arrive in order, starting at offset 0.
inline void applyXthBytes(uint8_t* frame, const uint8_t* data, const size_t size, const size_t offset,
                          const XthPass pass) {
  for (size_t i = 0; i < size; i++) {
    const size_t position = offset + i;
    if (position >= 2 * FRAME_BYTES) return;
    const uint8_t value = data[i];
    if (position < FRAME_BYTES) {
      frame[position] = pass == XthPass::Msb ? value : static_cast<uint8_t>(~value);
      continue;
    }
    uint8_t& out = frame[position - FRAME_BYTES];
    if (pass == XthPass::Base) {
      out &= static_cast<uint8_t>(~value);
    } else if (pass == XthPass::Lsb) {
      out &= value;
    } else {
      out ^= value;
    }
  }
}

// An XTG page is stored row by row (60 bytes a row), so each 8x8 block of it is
// turned on its side. Transpose from Hacker's Delight, section 7-3.
inline void copyXtgPage(uint8_t* frame, const uint8_t* page) {
  constexpr size_t pageRowBytes = FRAME_PAGE_WIDTH / 8;
  constexpr size_t frameRowBytes = FRAME_PANEL_WIDTH / 8;
  for (size_t top = 0; top < FRAME_PAGE_HEIGHT; top += 8) {
    for (size_t column = 0; column < pageRowBytes; column++) {
      const uint8_t* rows = page + top * pageRowBytes + column;
      uint32_t upper = (static_cast<uint32_t>(rows[0]) << 24) | (static_cast<uint32_t>(rows[pageRowBytes]) << 16) |
                       (static_cast<uint32_t>(rows[2 * pageRowBytes]) << 8) | rows[3 * pageRowBytes];
      uint32_t lower = (static_cast<uint32_t>(rows[4 * pageRowBytes]) << 24) |
                       (static_cast<uint32_t>(rows[5 * pageRowBytes]) << 16) |
                       (static_cast<uint32_t>(rows[6 * pageRowBytes]) << 8) | rows[7 * pageRowBytes];
      uint32_t swap = (upper ^ (upper >> 7)) & 0x00AA00AA;
      upper ^= swap ^ (swap << 7);
      swap = (lower ^ (lower >> 7)) & 0x00AA00AA;
      lower ^= swap ^ (swap << 7);
      swap = (upper ^ (upper >> 14)) & 0x0000CCCC;
      upper ^= swap ^ (swap << 14);
      swap = (lower ^ (lower >> 14)) & 0x0000CCCC;
      lower ^= swap ^ (swap << 14);
      swap = (upper & 0xF0F0F0F0) | ((lower >> 4) & 0x0F0F0F0F);
      lower = ((upper << 4) & 0xF0F0F0F0) | (lower & 0x0F0F0F0F);
      upper = swap;

      // Page column x is framebuffer row 479 - x.
      uint8_t* out = frame + (FRAME_PANEL_HEIGHT - 1 - column * 8) * frameRowBytes + top / 8;
      for (int bit = 0; bit < 4; bit++) {
        out[-static_cast<ptrdiff_t>(bit * frameRowBytes)] = static_cast<uint8_t>(upper >> (24 - bit * 8));
        out[-static_cast<ptrdiff_t>((bit + 4) * frameRowBytes)] = static_cast<uint8_t>(lower >> (24 - bit * 8));
      }
    }
  }
}

// Turns a frame copied for portrait into the one for inverted portrait.
inline void rotateFrame180(uint8_t* frame) {
  const auto reverseBits = [](uint8_t value) {
    value = static_cast<uint8_t>((value >> 4) | (value << 4));
    value = static_cast<uint8_t>(((value & 0xCC) >> 2) | ((value & 0x33) << 2));
    return static_cast<uint8_t>(((value & 0xAA) >> 1) | ((value & 0x55) << 1));
  };
  for (size_t front = 0, back = FRAME_BYTES - 1; front < back; front++, back--) {
    const uint8_t value = reverseBits(frame[front]);
    frame[front] = reverseBits(frame[back]);
    frame[back] = value;
  }
}

}  // namespace xtc
