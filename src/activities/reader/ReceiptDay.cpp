#include "ReceiptDay.h"

#include <Logging.h>
#include <Memory.h>
#include <strings.h>

#include <cstring>

#include "ReadingStatsUtils.h"
#include "sync/SyncFiles.h"

namespace ReceiptDay {
namespace {
constexpr char FILE_PATH[] = "/.crosspoint/receipt_day.bin";
constexpr uint8_t FILE_VERSION = 1;
static_assert(sizeof(Book) == 92 && sizeof(Day) == 848, "Bump FILE_VERSION when the record layout changes");

// Reading not yet written to the card. One book at a time, so it stays small.
struct Pending {
  uint32_t day = NO_DAY;
  uint32_t key = 0;
  uint32_t seconds = 0;
  uint32_t pages = 0;
  char title[TITLE_BYTES] = {};
} pending;

void copyText(char* out, const size_t capacity, const char* text) {
  size_t length = strlen(text);
  if (length >= capacity) {
    length = capacity - 1;
    while (length > 0 && (static_cast<uint8_t>(text[length]) & 0xC0) == 0x80) --length;
  }
  memcpy(out, text, length);
  out[length] = '\0';
}

uint32_t bookKey(const char* path) {
  uint32_t hash = 2166136261u;
  for (const char* p = path; *p; ++p) hash = (hash ^ static_cast<uint8_t>(*p)) * 16777619u;
  return hash ? hash : 1;
}

// Cleared field by field: a temporary Day would put 850 bytes on the stack.
void startDay(Day& record, const uint32_t day) {
  if (record.day == day) return;
  record.day = day;
  record.pages = 0;
  for (auto& book : record.books) book = Book{};
  memset(record.words, 0, sizeof(record.words));
}

void addToBook(Day& record, const uint32_t day, const uint32_t key, const char* title, const uint32_t seconds,
               const uint32_t pages) {
  startDay(record, day);
  record.pages += pages;
  Book* slot = nullptr;
  for (auto& book : record.books) {
    if (book.key == key) {
      slot = &book;
      break;
    }
    // Otherwise the first free slot, or failing that the least read book.
    if (!slot || (slot->key != 0 && (book.key == 0 || book.seconds < slot->seconds))) slot = &book;
  }
  if (slot->key != key) {
    *slot = Book{};
    slot->key = key;
  }
  slot->seconds += seconds;
  slot->pages += pages;
  copyText(slot->title, sizeof(slot->title), title);
}

bool hasPending() { return pending.key != 0 && (pending.seconds != 0 || pending.pages != 0); }

void addPending(Day& record) {
  addToBook(record, pending.day, pending.key, pending.title, pending.seconds, pending.pages);
}

bool readFile(Day& out) {
  SyncFiles::Reader reader(FILE_PATH);
  uint8_t version = 0;
  if (reader.open() == SyncFiles::Reader::Source::None || !reader.pod(version) || version != FILE_VERSION ||
      !reader.read(&out, sizeof(out))) {
    return false;
  }
  for (auto& book : out.books) book.title[TITLE_BYTES - 1] = '\0';
  for (auto& word : out.words) word[WORD_BYTES - 1] = '\0';
  return true;
}

bool writeFile(const Day& record) {
  SyncFiles::Writer writer(FILE_PATH);
  if (writer.open() && writer.pod(FILE_VERSION) && writer.write(&record, sizeof(record)) && writer.commit()) {
    return true;
  }
  LOG_ERR("RECEIPT", "Cannot save today's reading");
  return false;
}

// The record on the card, or an empty one. Null when memory runs out.
std::unique_ptr<Day> openRecord() {
  auto record = makeUniqueNoThrow<Day>();
  if (!record) {
    LOG_ERR("RECEIPT", "Cannot allocate %u bytes for today's reading", static_cast<unsigned>(sizeof(Day)));
    return record;
  }
  if (!readFile(*record)) record->day = NO_DAY;
  return record;
}
}  // namespace

void addReading(Day& record, const uint32_t day, const char* bookPath, const char* title, const uint32_t seconds,
                const uint32_t pages) {
  addToBook(record, day, bookKey(bookPath), title, seconds, pages);
}

size_t wordCount(const Day& record) {
  size_t count = 0;
  while (count < MAX_WORDS && record.words[count][0] != '\0') ++count;
  return count;
}

void addWord(Day& record, const uint32_t day, const char* word) {
  startDay(record, day);
  char cut[WORD_BYTES];
  copyText(cut, sizeof(cut), word);
  if (cut[0] == '\0') return;
  size_t count = wordCount(record);
  // A repeated word moves to the end; a full list drops its oldest.
  size_t drop = 0;
  while (drop < count && strcasecmp(record.words[drop], cut) != 0) ++drop;
  if (drop == count && count == MAX_WORDS) drop = 0;
  if (drop < count) {
    memmove(record.words[drop], record.words[drop + 1], (count - drop - 1) * WORD_BYTES);
    record.words[--count][0] = '\0';
  }
  memcpy(record.words[count], cut, sizeof(cut));
}

size_t topBooks(const Day& record, const Book* (&out)[SHOWN_BOOKS]) {
  size_t count = 0;
  for (const auto& book : record.books) {
    if (book.key == 0 || (book.seconds == 0 && book.pages == 0)) continue;
    size_t at = 0;
    while (at < count && out[at]->seconds >= book.seconds) ++at;
    if (at == SHOWN_BOOKS) continue;
    if (count < SHOWN_BOOKS) ++count;
    for (size_t i = count - 1; i > at; --i) out[i] = out[i - 1];
    out[at] = &book;
  }
  return count;
}

LoyaltyCard loyaltyCard(const uint16_t streak) {
  if (streak == 0) return {1, 0};
  return {static_cast<uint16_t>((streak - 1) / 7 + 1), static_cast<uint8_t>((streak - 1) % 7 + 1)};
}

void record(const uint32_t day, const char* bookPath, const char* title, const uint32_t seconds) {
  const uint32_t key = bookKey(bookPath);
  if (hasPending() && (pending.key != key || pending.day != day) && !flush()) {
    LOG_ERR("RECEIPT", "Dropping unsaved reading of the previous book");
    pending.seconds = pending.pages = 0;
  }
  pending.day = day;
  pending.key = key;
  pending.seconds += seconds;
  copyText(pending.title, sizeof(pending.title), title);
}

void notePage() { ++pending.pages; }

bool flush() {
  if (!hasPending()) return true;
  auto record = openRecord();
  if (!record) return false;
  addPending(*record);
  if (!writeFile(*record)) return false;
  // The book goes too: a page counted before its time arrives may belong to the next one.
  pending = Pending{};
  return true;
}

bool checkpointIfDue() { return pending.seconds < READING_STATS_CHECKPOINT_SECONDS || flush(); }

void recordWord(const uint32_t day, const char* word) {
  // Waiting reading goes first, so it cannot later replace a newer day.
  if (!flush()) LOG_ERR("RECEIPT", "Reading still waiting while saving a word");
  auto record = openRecord();
  if (!record) return;
  addWord(*record, day, word);
  writeFile(*record);
}

bool load(const uint32_t day, Day& out) {
  bool found = readFile(out) && out.day == day;
  if (!found) {
    out.day = NO_DAY;
    startDay(out, day);
  }
  if (hasPending() && pending.day == day) {
    addPending(out);
    found = true;
  }
  return found;
}

void reset() {
  pending = Pending{};
  SyncFiles::removeAll(FILE_PATH);
}

#ifdef RECEIPT_DAY_TEST
void forgetPendingForTest() { pending = Pending{}; }
#endif
}  // namespace ReceiptDay
