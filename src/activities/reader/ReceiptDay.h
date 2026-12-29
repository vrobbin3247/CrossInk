#pragma once
#include <cstddef>
#include <cstdint>

// What was read today, for the Night Owl reading receipt sleep screen. Only one day is kept, on the
// card at /.crosspoint/receipt_day.bin (docs/file-formats.md). Nothing here is synced or uploaded.
namespace ReceiptDay {
constexpr size_t MAX_BOOKS = 6;  // More than are shown, so the two most read can be picked.
constexpr size_t SHOWN_BOOKS = 2;
constexpr size_t MAX_WORDS = 9;
constexpr size_t TITLE_BYTES = 80;
constexpr size_t WORD_BYTES = 32;
constexpr uint32_t NO_DAY = UINT32_MAX;

struct Book {
  uint32_t key = 0;  // Hash of the book's path; 0 means the slot is free.
  uint32_t seconds = 0;
  uint32_t pages = 0;
  char title[TITLE_BYTES] = {};
};

// About 850 bytes, so callers keep it on the heap.
struct Day {
  uint32_t day = NO_DAY;  // readingStatsDayIndex
  uint32_t pages = 0;
  Book books[MAX_BOOKS];
  char words[MAX_WORDS][WORD_BYTES] = {};  // Oldest first; an empty string ends the list.
};

// Adds a book's reading to the record. A different day starts a fresh one.
void addReading(Day& record, uint32_t day, const char* bookPath, const char* title, uint32_t seconds, uint32_t pages);
// Keeps the last MAX_WORDS different words.
void addWord(Day& record, uint32_t day, const char* word);
size_t wordCount(const Day& record);
// Most read first. Returns how many entries of `out` are set.
size_t topBooks(const Day& record, const Book* (&out)[SHOWN_BOOKS]);

// The loyalty card: seven beans, and a new card after each full one.
struct LoyaltyCard {
  uint16_t number;
  uint8_t filled;
};
LoyaltyCard loyaltyCard(uint16_t streak);

// Reader hooks. Time and pages wait in RAM and are written every few minutes and when a book closes.
void record(uint32_t day, const char* bookPath, const char* title, uint32_t seconds);
void notePage();
void recordWord(uint32_t day, const char* word);
bool checkpointIfDue();
bool flush();
// The day's record, including anything not yet written. False if nothing was recorded for `day`.
bool load(uint32_t day, Day& out);
// Forgets everything, including the file.
void reset();
#ifdef RECEIPT_DAY_TEST
void forgetPendingForTest();
#endif
}  // namespace ReceiptDay
