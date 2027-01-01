#include <XtcPageCache.h>
#include <gtest/gtest.h>

#include <cstring>
#include <vector>

namespace {

constexpr size_t BYTES = 64;

class XtcPageCacheTest : public ::testing::Test {
 protected:
  void SetUp() override {
    testPsramPresent = true;
    testPsramBuffersLeft = 100;
  }

  // Every byte of a page is its page number.
  const uint8_t* get(uint32_t page, bool succeed = true) {
    return cache.get(page, BYTES, [&](uint32_t wanted, uint8_t* buffer, size_t size) -> size_t {
      reads.push_back(wanted);
      std::memset(buffer, static_cast<int>(wanted), size);
      return succeed ? size : size / 2;
    });
  }

  XtcPageCache cache;
  std::vector<uint32_t> reads;
};

TEST_F(XtcPageCacheTest, APageHeldIsNotReadAgain) {
  ASSERT_NE(get(4), nullptr);
  const uint8_t* again = get(4);
  ASSERT_NE(again, nullptr);
  EXPECT_EQ(again[BYTES - 1], 4);
  EXPECT_EQ(reads, (std::vector<uint32_t>{4}));
}

// The page read ahead, the one on screen and the one just left all stay.
TEST_F(XtcPageCacheTest, KeepsTheNeighboursAndDropsTheFurthestPage) {
  for (uint32_t page : {0u, 1u, 2u}) get(page);
  get(3);
  EXPECT_FALSE(cache.holds(0));
  EXPECT_TRUE(cache.holds(1));
  EXPECT_TRUE(cache.holds(2));
  EXPECT_TRUE(cache.holds(3));
  EXPECT_EQ(get(2)[0], 2);
  EXPECT_EQ(reads.size(), 4u);
}

TEST_F(XtcPageCacheTest, WithoutPsramNothingIsRead) {
  testPsramPresent = false;
  EXPECT_EQ(get(0), nullptr);
  EXPECT_TRUE(reads.empty());
}

TEST_F(XtcPageCacheTest, AShortReadIsNotKept) {
  EXPECT_EQ(get(7, /*succeed=*/false), nullptr);
  EXPECT_FALSE(cache.holds(7));
  ASSERT_NE(get(7), nullptr);
  EXPECT_EQ(reads.size(), 2u);
}

TEST_F(XtcPageCacheTest, WithRoomForOnePageTheBufferIsReused) {
  testPsramBuffersLeft = 1;
  ASSERT_NE(get(0), nullptr);
  const uint8_t* second = get(1);
  ASSERT_NE(second, nullptr);
  EXPECT_EQ(second[0], 1);
  EXPECT_FALSE(cache.holds(0));
}

TEST_F(XtcPageCacheTest, ReleaseForgetsEverything) {
  get(0);
  cache.release();
  EXPECT_FALSE(cache.holds(0));
  ASSERT_NE(get(0), nullptr);
  EXPECT_EQ(reads.size(), 2u);
}

}  // namespace
