#include <HalStorage.h>
#include <gtest/gtest.h>

#include <cstring>
#include <memory>
#include <string>

#include "ReceiptDay.h"

using namespace ReceiptDay;

namespace {
constexpr uint32_t MONDAY = 9859;
constexpr uint32_t TUESDAY = MONDAY + 1;

class ReceiptDayTest : public ::testing::Test {
 protected:
  void SetUp() override {
    reset();
    Storage.reset();
  }
  std::unique_ptr<Day> day = std::make_unique<Day>();
};

std::string titles(const Day& record) {
  const Book* top[SHOWN_BOOKS]{};
  std::string out;
  const size_t count = topBooks(record, top);
  for (size_t i = 0; i < count; ++i) out += std::string(out.empty() ? "" : "|") + top[i]->title;
  return out;
}

std::string words(const Day& record) {
  std::string out;
  for (size_t i = 0; i < wordCount(record); ++i) out += std::string(out.empty() ? "" : " ") + record.words[i];
  return out;
}
}  // namespace

TEST_F(ReceiptDayTest, ShowsTheTwoMostReadBooksWithTheirTotals) {
  addReading(*day, MONDAY, "/a.epub", "Short", 60, 1);
  addReading(*day, MONDAY, "/b.epub", "Long", 600, 10);
  addReading(*day, MONDAY, "/c.epub", "Middle", 300, 4);
  addReading(*day, MONDAY, "/b.epub", "Long", 100, 2);
  EXPECT_EQ(titles(*day), "Long|Middle");
  const Book* top[SHOWN_BOOKS]{};
  ASSERT_EQ(topBooks(*day, top), 2u);
  EXPECT_EQ(top[0]->seconds, 700u);
  EXPECT_EQ(top[0]->pages, 12u);
  EXPECT_EQ(day->pages, 17u);
}

TEST_F(ReceiptDayTest, ASeventhBookReplacesTheLeastRead) {
  for (int i = 0; i < 6; ++i) {
    const std::string path = "/" + std::to_string(i);
    addReading(*day, MONDAY, path.c_str(), path.c_str(), 100 + i, 1);
  }
  addReading(*day, MONDAY, "/new", "New", 5000, 3);
  EXPECT_EQ(titles(*day), "New|/5");
  EXPECT_EQ(day->pages, 9u);
}

TEST_F(ReceiptDayTest, ANewDayStartsFresh) {
  addReading(*day, MONDAY, "/a.epub", "Old", 600, 10);
  addWord(*day, MONDAY, "arcane");
  addReading(*day, TUESDAY, "/b.epub", "New", 60, 1);
  EXPECT_EQ(titles(*day), "New");
  EXPECT_EQ(day->pages, 1u);
  EXPECT_EQ(wordCount(*day), 0u);
}

TEST_F(ReceiptDayTest, KeepsTheLastNineDifferentWords) {
  for (int i = 1; i <= 11; ++i) addWord(*day, MONDAY, ("w" + std::to_string(i)).c_str());
  EXPECT_EQ(words(*day), "w3 w4 w5 w6 w7 w8 w9 w10 w11");
  addWord(*day, MONDAY, "W5");
  EXPECT_EQ(words(*day), "w3 w4 w6 w7 w8 w9 w10 w11 W5");
}

TEST_F(ReceiptDayTest, LongTextIsCutBetweenCharacters) {
  const std::string accents(40, 'a');
  std::string word = "a";
  for (int i = 0; i < 20; ++i) word += "\xC3\xA9";  // 41 bytes
  addWord(*day, MONDAY, word.c_str());
  EXPECT_EQ(std::strlen(day->words[0]), 31u);  // 'a' plus fifteen whole characters
  addReading(*day, MONDAY, "/a.epub", std::string(200, 't').c_str(), 60, 0);
  EXPECT_EQ(std::strlen(day->books[0].title), TITLE_BYTES - 1);
}

TEST_F(ReceiptDayTest, LoyaltyCardStartsAgainAfterSevenBeans) {
  const auto is = [](uint16_t streak, int number, int filled) {
    const auto card = loyaltyCard(streak);
    EXPECT_EQ(card.number, number) << streak;
    EXPECT_EQ(card.filled, filled) << streak;
  };
  is(0, 1, 0);
  is(6, 1, 6);
  is(7, 1, 7);
  is(8, 2, 1);
  is(14, 2, 7);
  is(15, 3, 1);
}

TEST_F(ReceiptDayTest, UnwrittenReadingIsIncludedAndSurvivesAFlush) {
  record(MONDAY, "/a.epub", "Book", 30);
  notePage();
  notePage();
  ASSERT_TRUE(load(MONDAY, *day));
  EXPECT_EQ(day->pages, 2u);
  EXPECT_EQ(day->books[0].seconds, 30u);
  EXPECT_TRUE(flush());
  forgetPendingForTest();  // As after a restart.
  *day = Day{};
  ASSERT_TRUE(load(MONDAY, *day));
  EXPECT_EQ(day->pages, 2u);
  EXPECT_EQ(titles(*day), "Book");
  EXPECT_FALSE(load(TUESDAY, *day));
}

TEST_F(ReceiptDayTest, SwitchingBooksKeepsEachOnesTime) {
  record(MONDAY, "/a.epub", "First", 40);
  notePage();
  record(MONDAY, "/b.epub", "Second", 20);
  ASSERT_TRUE(load(MONDAY, *day));
  EXPECT_EQ(titles(*day), "First|Second");
  EXPECT_EQ(day->books[0].pages, 1u);
}

TEST_F(ReceiptDayTest, APageTurnedBeforeItsTimeArrivesBelongsToTheNewBook) {
  record(MONDAY, "/a.epub", "First", 40);
  EXPECT_TRUE(flush());  // The first book is closed.
  notePage();            // The reader counts a turn before it records the page's time.
  record(MONDAY, "/b.epub", "Second", 20);
  ASSERT_TRUE(load(MONDAY, *day));
  EXPECT_EQ(day->books[0].pages, 0u);
  EXPECT_EQ(day->books[1].pages, 1u);
}

TEST_F(ReceiptDayTest, WritesOnlyAfterFiveMinutesOfReading) {
  record(MONDAY, "/a.epub", "Book", 200);
  EXPECT_TRUE(checkpointIfDue());
  forgetPendingForTest();
  EXPECT_FALSE(load(MONDAY, *day));
  record(MONDAY, "/a.epub", "Book", 300);
  EXPECT_TRUE(checkpointIfDue());
  forgetPendingForTest();
  EXPECT_TRUE(load(MONDAY, *day));
}

TEST_F(ReceiptDayTest, ALookedUpWordIsSavedAlongWithWaitingReading) {
  record(MONDAY, "/a.epub", "Book", 30);
  recordWord(MONDAY, "laconic");
  forgetPendingForTest();
  ASSERT_TRUE(load(MONDAY, *day));
  EXPECT_EQ(words(*day), "laconic");
  EXPECT_EQ(titles(*day), "Book");
}

TEST_F(ReceiptDayTest, ResetForgetsTheDay) {
  record(MONDAY, "/a.epub", "Book", 30);
  EXPECT_TRUE(flush());
  reset();
  EXPECT_FALSE(load(MONDAY, *day));
}
