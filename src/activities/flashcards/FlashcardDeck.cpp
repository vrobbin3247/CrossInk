#include "FlashcardDeck.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <OwnedFileSwap.h>
#include <strings.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "util/LookupHistory.h"

namespace {
constexpr char kCacheRoot[] = "/.crosspoint";
constexpr char kProgressPath[] = "/.crosspoint/flashcards.txt";
constexpr size_t kProgressCap = 32 * 1024;
}  // namespace

bool FlashcardDeck::available() { return Storage.exists("/.dictionaries") || Storage.exists("/dictionaries"); }

bool FlashcardDeck::load() {
  // One block of about 14 KB for the lifetime of the screen, so hundreds of
  // words do not fragment the heap with a string each.
  cards = makeUniqueNoThrow<Card[]>(kMaxCards);
  books = makeUniqueNoThrow<Book[]>(kMaxBooks);
  if (!cards || !books) {
    LOG_ERR("FLASH", "OOM allocating deck");
    return false;
  }
  collect();
  loadProgress();
  return true;
}

void FlashcardDeck::collect() {
  auto root = Storage.open(kCacheRoot);
  if (!root || !root.isDirectory()) return;

  char name[64];
  for (auto entry = root.openNextFile(); entry && cardCount < kMaxCards && bookCount < kMaxBooks;
       entry = root.openNextFile()) {
    const bool isDirectory = entry.isDirectory();
    entry.getName(name, sizeof(name));
    entry.close();
    if (!isDirectory || strncmp(name, "epub_", 5) != 0 || strlen(name) >= sizeof(Book::folder)) continue;

    const std::string cache = std::string(kCacheRoot) + "/" + name;
    if (!Storage.exists((cache + "/dictionary_history.txt").c_str())) continue;

    bool used = false;
    for (const auto& looked : LookupHistory::load(cache)) {
      if (cardCount >= kMaxCards) break;
      // Words that missed have no meaning under the spelling that was recorded.
      if (looked.status == LookupHistory::Status::NotFound || looked.status == LookupHistory::Status::Suggestion)
        continue;
      if (looked.word.size() >= kWordBytes || find(looked.word.c_str()) >= 0) continue;
      Card& card = cards[cardCount++];
      snprintf(card.word, sizeof(card.word), "%s", looked.word.c_str());
      card.seen = 0;
      card.box = 0;
      card.book = static_cast<uint8_t>(bookCount);
      used = true;
    }
    if (used) snprintf(books[bookCount++].folder, sizeof(Book::folder), "%s", name);
  }
  root.close();
}

int FlashcardDeck::find(const char* word) const {
  for (int i = 0; i < cardCount; ++i) {
    if (strcasecmp(cards[i].word, word) == 0) return i;
  }
  return -1;
}

// First line: rounds played. Then "box seen word" for each answered word.
void FlashcardDeck::loadProgress() {
  if (!OwnedFileSwap::recover(kProgressPath) || !Storage.exists(kProgressPath)) return;
  std::string text;
  if (!Storage.readFileToString("FLASH", kProgressPath, kProgressCap, text)) return;

  round = static_cast<uint32_t>(strtoul(text.c_str(), nullptr, 10)) + 1;
  size_t start = text.find('\n');
  while (start != std::string::npos && ++start < text.size()) {
    const size_t end = text.find('\n', start);
    if (end == std::string::npos) break;  // A partial last line is not an entry.
    text[end] = '\0';
    char* cursor = &text[start];
    const unsigned long box = strtoul(cursor, &cursor, 10);
    const unsigned long seen = strtoul(cursor, &cursor, 10);
    if (*cursor == ' ') {
      const int index = find(cursor + 1);
      if (index >= 0) {
        cards[index].box = static_cast<uint8_t>(std::min<unsigned long>(box, kTopBox));
        cards[index].seen = static_cast<uint32_t>(seen);
      }
    }
    start = end;
  }
}

void FlashcardDeck::cachePath(const int index, char* out, const size_t length) const {
  snprintf(out, length, "%s/%s", kCacheRoot, books[cards[index].book].folder);
}

int FlashcardDeck::pick(uint16_t* order, const int max) const {
  const auto weaker = [this](const int a, const int b) {
    if (cards[a].box != cards[b].box) return cards[a].box < cards[b].box;
    if (cards[a].seen != cards[b].seen) return cards[a].seen < cards[b].seen;
    return a < b;
  };
  int count = 0;
  int previous = -1;
  while (count < max) {
    int best = -1;
    for (int i = 0; i < cardCount; ++i) {
      if (previous >= 0 && !weaker(previous, i)) continue;
      if (best < 0 || weaker(i, best)) best = i;
    }
    if (best < 0) break;
    order[count++] = static_cast<uint16_t>(best);
    previous = best;
  }
  return count;
}

void FlashcardDeck::answer(const int index, const bool knewIt) {
  Card& card = cards[index];
  card.box = knewIt ? std::min<uint8_t>(card.box + 1, kTopBox) : 0;
  card.seen = round;
  dirty = true;
}

bool FlashcardDeck::save() {
  if (!dirty) return true;
  const std::string staged = std::string(kProgressPath) + ".tmp";
  HalFile file;
  if (!Storage.openFileForWrite("FLASH", staged.c_str(), file)) {
    LOG_ERR("FLASH", "Cannot save progress");
    return false;
  }
  char line[kWordBytes + 24];
  int length = snprintf(line, sizeof(line), "%u\n", static_cast<unsigned>(round));
  bool ok = file.write(line, length) == static_cast<size_t>(length);
  for (int i = 0; ok && i < cardCount; ++i) {
    if (cards[i].seen == 0) continue;
    length = snprintf(line, sizeof(line), "%u %u %s\n", static_cast<unsigned>(cards[i].box),
                      static_cast<unsigned>(cards[i].seen), cards[i].word);
    ok = file.write(line, length) == static_cast<size_t>(length);
  }
  const bool synced = ok && file.sync();
  const bool closed = file.close();
  if (!synced || !closed || !OwnedFileSwap::publish(kProgressPath, staged)) {
    LOG_ERR("FLASH", "Cannot save progress");
    Storage.remove(staged.c_str());
    return false;
  }
  dirty = false;
  ++round;
  return true;
}
