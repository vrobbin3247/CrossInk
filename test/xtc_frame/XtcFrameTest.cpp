// The byte-wise page copies must produce exactly what drawing the page pixel by
// pixel produced. The reference below is that per-pixel drawing.
#include <XtcFrame.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <random>
#include <vector>

using namespace xtc;

namespace {

constexpr int PANEL_WIDTH = 800;
constexpr int PANEL_HEIGHT = 480;
constexpr int PAGE_WIDTH = 480;
constexpr int PAGE_HEIGHT = 800;
constexpr size_t PLANE_BYTES = PAGE_WIDTH * PAGE_HEIGHT / 8;

// GfxRenderer's drawPixel/isPixelBlack on an 800x480 panel.
struct Panel {
  std::vector<uint8_t> frame;
  bool inverted;
  Panel(uint8_t fill, bool inverted = false) : frame(FRAME_BYTES, fill), inverted(inverted) {}

  void locate(int x, int y, size_t& byte, uint8_t& mask) const {
    const int phyX = inverted ? PANEL_WIDTH - 1 - y : y;
    const int phyY = inverted ? x : PANEL_HEIGHT - 1 - x;
    byte = static_cast<size_t>(phyY) * (PANEL_WIDTH / 8) + phyX / 8;
    mask = static_cast<uint8_t>(1u << (7 - phyX % 8));
  }
  void drawPixel(int x, int y, bool black) {
    size_t byte;
    uint8_t mask;
    locate(x, y, byte, mask);
    if (black)
      frame[byte] &= static_cast<uint8_t>(~mask);
    else
      frame[byte] |= mask;
  }
  bool isPixelBlack(int x, int y) const {
    size_t byte;
    uint8_t mask;
    locate(x, y, byte, mask);
    return !(frame[byte] & mask);
  }
};

std::vector<uint8_t> randomBytes(size_t size, unsigned seed) {
  std::mt19937 generator(seed);
  std::vector<uint8_t> bytes(size);
  for (auto& byte : bytes) byte = static_cast<uint8_t>(generator());
  return bytes;
}

void drawXthByPixel(Panel& panel, const std::vector<uint8_t>& page, XthPass pass) {
  constexpr size_t colBytes = PAGE_HEIGHT / 8;
  for (size_t i = 0; i < page.size(); i++) {
    const bool secondPlane = i >= PLANE_BYTES;
    const size_t planeOffset = secondPlane ? i - PLANE_BYTES : i;
    const int x = PAGE_WIDTH - 1 - static_cast<int>(planeOffset / colBytes);
    for (int bit = 0; bit < 8; bit++) {
      const int y = static_cast<int>(planeOffset % colBytes) * 8 + bit;
      const bool set = (page[i] >> (7 - bit)) & 1;
      switch (pass) {
        case XthPass::Base:
          if (set) panel.drawPixel(x, y, true);
          break;
        case XthPass::Lsb:
          if (!set) panel.drawPixel(x, y, secondPlane);
          break;
        case XthPass::Msb:
          if (!secondPlane && set)
            panel.drawPixel(x, y, false);
          else if (secondPlane && set)
            panel.drawPixel(x, y, !panel.isPixelBlack(x, y));
          break;
      }
    }
  }
}

class XtcFrameXth : public ::testing::TestWithParam<XthPass> {};

TEST_P(XtcFrameXth, WholePageMatchesPerPixelDrawing) {
  const XthPass pass = GetParam();
  const auto page = randomBytes(2 * PLANE_BYTES, 1);
  Panel expected(pass == XthPass::Base ? 0xFF : 0x00);
  drawXthByPixel(expected, page, pass);

  std::vector<uint8_t> frame(FRAME_BYTES, 0xA5);  // whatever was there is overwritten
  applyXthBytes(frame.data(), page.data(), page.size(), 0, pass);

  EXPECT_EQ(frame, expected.frame);
}

// The card is read in chunks, and one of them straddles the two planes.
TEST_P(XtcFrameXth, ChunksGiveTheSameFrame) {
  const XthPass pass = GetParam();
  const auto page = randomBytes(2 * PLANE_BYTES, 2);
  std::vector<uint8_t> whole(FRAME_BYTES);
  applyXthBytes(whole.data(), page.data(), page.size(), 0, pass);

  std::vector<uint8_t> chunked(FRAME_BYTES, 0xA5);
  for (size_t offset = 0; offset < page.size(); offset += 1023) {
    const size_t size = std::min<size_t>(1023, page.size() - offset);
    applyXthBytes(chunked.data(), page.data() + offset, size, offset, pass);
  }

  EXPECT_EQ(chunked, whole);
}

TEST_P(XtcFrameXth, BytesPastThePageAreIgnored) {
  const XthPass pass = GetParam();
  const auto page = randomBytes(2 * PLANE_BYTES + 512, 3);
  std::vector<uint8_t> exact(FRAME_BYTES);
  applyXthBytes(exact.data(), page.data(), 2 * PLANE_BYTES, 0, pass);

  std::vector<uint8_t> longer(FRAME_BYTES);
  applyXthBytes(longer.data(), page.data(), page.size(), 0, pass);

  EXPECT_EQ(longer, exact);
}

INSTANTIATE_TEST_SUITE_P(Passes, XtcFrameXth, ::testing::Values(XthPass::Base, XthPass::Lsb, XthPass::Msb));

TEST(XtcFrame, XtgPageMatchesPerPixelDrawing) {
  const auto page = randomBytes(PAGE_WIDTH / 8 * PAGE_HEIGHT, 4);
  Panel expected(0xFF);
  for (int y = 0; y < PAGE_HEIGHT; y++) {
    for (int x = 0; x < PAGE_WIDTH; x++) {
      if (!((page[y * (PAGE_WIDTH / 8) + x / 8] >> (7 - x % 8)) & 1)) expected.drawPixel(x, y, true);
    }
  }

  std::vector<uint8_t> frame(FRAME_BYTES, 0xA5);
  copyXtgPage(frame.data(), page.data());

  EXPECT_EQ(frame, expected.frame);
}

TEST(XtcFrame, RotatingGivesTheInvertedPortraitFrame) {
  const auto page = randomBytes(2 * PLANE_BYTES, 5);
  Panel expected(0xFF, /*inverted=*/true);
  drawXthByPixel(expected, page, XthPass::Base);

  std::vector<uint8_t> frame(FRAME_BYTES);
  applyXthBytes(frame.data(), page.data(), page.size(), 0, XthPass::Base);
  rotateFrame180(frame.data());

  EXPECT_EQ(frame, expected.frame);
}

}  // namespace
