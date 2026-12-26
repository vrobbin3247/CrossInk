#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

// The words looked up across all books, and how well each one is known.
// A new or missed word is in box 0; each "Got it" moves it up one box. Rounds
// show the lowest box first, then whatever has gone unseen the longest.
class FlashcardDeck {
 public:
  static constexpr int kMaxCards = 300;
  static constexpr int kMaxBooks = 64;
  static constexpr int kRoundSize = 20;
  static constexpr uint8_t kTopBox = 4;
  static constexpr size_t kWordBytes = 40;
  static constexpr size_t kCachePathBytes = 48;

  // True when the card has a dictionary folder, so meanings can be shown.
  static bool available();

  // Reads lookup histories and saved progress. False when out of memory.
  bool load();

  int size() const { return cardCount; }
  const char* wordAt(int index) const { return cards[index].word; }
  uint8_t box(int index) const { return cards[index].box; }
  bool isNew(int index) const { return cards[index].seen == 0; }
  // Cache folder of the book the word was looked up in, for its dictionary.
  void cachePath(int index, char* out, size_t length) const;
  // Fills order with up to max card indices for the next round.
  int pick(uint16_t* order, int max) const;
  void answer(int index, bool knewIt);
  // Writes progress if anything was answered since the last save.
  bool save();

 private:
  struct Card {
    char word[kWordBytes];
    uint32_t seen;  // Round the word was last answered in; 0 when never.
    uint8_t book;
    uint8_t box;
  };
  struct Book {
    char folder[32];
  };

  std::unique_ptr<Card[]> cards;
  std::unique_ptr<Book[]> books;
  int cardCount = 0;
  int bookCount = 0;
  uint32_t round = 1;
  bool dirty = false;

  void collect();
  void loadProgress();
  int find(const char* word) const;
};
