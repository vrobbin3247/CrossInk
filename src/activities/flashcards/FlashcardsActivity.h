#pragma once

#include <bitset>
#include <memory>
#include <string>
#include <vector>

#include "FlashcardDeck.h"
#include "activities/Activity.h"

struct Rect;

// Flashcards made from the words looked up while reading: the word, then its
// dictionary meaning, then "Got it" or "Again".
class FlashcardsActivity final : public Activity {
 public:
  FlashcardsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Flashcards", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class State { Front, Back, Summary, NoWords, NoDictionary };

  // One piece of a meaning: a part of speech, a numbered sense, a synonym box
  // or plain text.
  struct Block {
    enum class Kind : uint8_t { Heading, Sense, Chip, Text };
    Kind kind = Kind::Text;
    uint8_t number = 0;
    std::string label;               // Heading name, sense tag or chip label.
    std::vector<std::string> lines;  // Wrapped text; a chip's value.
  };

  // Missed words come back at the end of the round, up to this many cards.
  static constexpr int kQueueSize = FlashcardDeck::kRoundSize * 3;

  std::unique_ptr<FlashcardDeck> deck;
  uint16_t queue[kQueueSize] = {};
  bool wrong[kQueueSize] = {};  // Answered "Again" at this place in the queue.
  int queued = 0;
  int position = 0;
  int roundWords = 0;
  int got = 0;  // Words known at the first try this round.
  std::bitset<FlashcardDeck::kMaxCards> missed;
  State state = State::NoWords;

  std::vector<Block> meaning;
  std::vector<uint16_t> pageStarts;  // First block of each page.
  int page = 0;

  void startRound();
  void startMissedRound();
  void beginRound(int cards);
  void reveal();
  void rate(bool knewIt);
  void loadMeaning();
  void layoutMeaning(const std::string& text);

  // Drawing (FlashcardsScreens.cpp).
  Rect cardRect() const;
  int textWidth() const;  // Room for a meaning inside the card.
  int meaningHeight() const;
  int blockHeight(const Block& block, bool firstOnPage) const;
  void drawTitle() const;
  void drawRoundBar() const;
  void drawDeck(const Rect& card, bool dottedInset) const;
  void drawCardTop(const Rect& card) const;
  void drawFront(const Rect& card) const;
  void drawBack(const Rect& card) const;
  void drawSummary(const Rect& card) const;
  void drawMessage(const Rect& card, const char* title, const char* detail) const;
};
