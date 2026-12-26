// Groups the Library shelf's books into series for the Series tab.

#include <LibraryText.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "LibraryActivity.h"

namespace {
constexpr uint8_t kShelfDone = 101;  // As in LibraryShelf.cpp.
}

void LibraryActivity::resetShelfSeries() {
  shelfSeries.reset();
  shelfSeriesMembers.reset();
  shelfSeriesCount = 0;
  shelfSeriesBuilt = false;
  openSeries = -1;
}

void LibraryActivity::buildShelfSeries() {
  resetShelfSeries();
  shelfSeriesBuilt = true;
  if (shelfTotal == 0 || !index.isOpen()) return;

  // At most 8 bytes per listed book, plus 2 per indexed book while building.
  const uint16_t total = index.bookCount();
  auto entryOf = makeUniqueNoThrow<uint16_t[]>(total);
  shelfSeriesMembers = makeUniqueNoThrow<uint16_t[]>(shelfTotal);
  shelfSeries = makeUniqueNoThrow<ShelfSeries[]>(shelfTotal);
  if (!entryOf || !shelfSeriesMembers || !shelfSeries) {
    LOG_ERR("LIB", "Cannot allocate Library series");
    resetShelfSeries();
    filterFailed = true;
    return;
  }
  std::fill(entryOf.get(), entryOf.get() + total, UINT16_MAX);
  for (uint16_t i = 0; i < shelfTotal; ++i) entryOf[shelfOrdinals[i]] = i;

  // The index already orders books by series name, then by number within it.
  std::string name;
  std::string folded;
  std::string previous;
  uint16_t members = 0;
  int openFirst = -1;
  for (uint16_t row = 0; row < total; ++row) {
    if ((row & 15) == 15) delay(1);
    const uint16_t ordinal = index.ordinalForRow(library::SortOrder::SeriesAsc, row);
    if (ordinal >= total || entryOf[ordinal] == UINT16_MAX) continue;
    library::ClixRecord record{};
    if (!index.readRecord(ordinal, record) || !index.readSeries(record, name) || name.empty()) continue;
    library::foldInto(name, folded);
    if (shelfSeriesCount == 0 || folded != previous) {
      shelfSeries[shelfSeriesCount++] = {members, 0, 0, UINT16_MAX};
      previous = folded;
      if (!openSeriesName.empty() && folded == openSeriesName) openFirst = members;
    }
    ShelfSeries& series = shelfSeries[shelfSeriesCount - 1];
    series.rank = std::min(series.rank, entryOf[ordinal]);
    ++series.size;
    shelfSeriesMembers[members++] = entryOf[ordinal];
  }

  // Continue the book being read (the most recent, under Recent), otherwise the
  // first unfinished one, otherwise the last.
  for (uint16_t i = 0; i < shelfSeriesCount; ++i) {
    ShelfSeries& series = shelfSeries[i];
    int current = -1;
    uint16_t best = UINT16_MAX;
    for (uint16_t k = 0; k < series.size; ++k) {
      const uint16_t entry = shelfSeriesMembers[series.first + k];
      if (shelfStatus[entry] > 0 && shelfStatus[entry] < kShelfDone && entry < best) {
        best = entry;
        current = k;
      }
    }
    for (uint16_t k = 0; current < 0 && k < series.size; ++k) {
      if (shelfStatus[shelfSeriesMembers[series.first + k]] != kShelfDone) current = k;
    }
    series.current = current < 0 ? series.size - 1 : current;
  }

  // Title and Series sorts keep the series names in order; the rest place each
  // series by its first book under that sort.
  ShelfSeries* const begin = shelfSeries.get();
  if (sort == Sort::Title || sort == Sort::Series) {
    if (descending) std::reverse(begin, begin + shelfSeriesCount);
  } else {
    std::sort(begin, begin + shelfSeriesCount,
              [](const ShelfSeries& a, const ShelfSeries& b) { return a.rank < b.rank; });
  }

  for (uint16_t i = 0; openFirst >= 0 && i < shelfSeriesCount; ++i) {
    if (shelfSeries[i].first == openFirst && shelfSeries[i].size > 1) openSeries = i;
  }
  if (openSeries < 0) openSeriesName.clear();
}

int LibraryActivity::shelfRowCount() const {
  if (shelfFilter != ShelfFilter::Series) return shelfCounts[static_cast<int>(shelfFilter)];
  return openSeries >= 0 ? shelfSeries[openSeries].size : shelfSeriesCount;
}

// Lists one series' books, or with -1 returns to the list on the one just left.
void LibraryActivity::showShelfSeries(const int series) {
  const int left = openSeries;
  openSeries = series;
  openSeriesName.clear();
  if (series >= 0) {
    std::string name;
    const ShelfSeries& shown = shelfSeries[series];
    if (readShelfSeriesName(shelfSeriesMembers[shown.first], name)) library::foldInto(name, openSeriesName);
    selection = CONTROL_COUNT + shown.current;
  } else {
    selection = CONTROL_COUNT + std::max(0, left);
  }
  shelfFocus = ShelfFocus::Books;
  shelfCoverPage = shelfLoadingPage = -1;
  requestUpdate();
}

bool LibraryActivity::readShelfSeriesName(const int entry, std::string& out) {
  library::ClixRecord record{};
  return entry >= 0 && index.readRecord(shelfOrdinals[entry], record) && index.readSeries(record, out);
}

// The book's own number in its series, such as "3" or "2.5".
bool LibraryActivity::readShelfSeriesNumber(const int entry, char* out, const size_t size) {
  library::ClixRecord record{};
  uint32_t encoded = library::CLIX_UNKNOWN_SERIES_POSITION;
  if (entry < 0 || !index.readRecord(shelfOrdinals[entry], record) || !index.readSeriesPosition(record, encoded) ||
      encoded == library::CLIX_UNKNOWN_SERIES_POSITION) {
    return false;
  }
  // Undo the sortable encoding of the float.
  const uint32_t bits = encoded & 0x80000000u ? encoded ^ 0x80000000u : ~encoded;
  float value = 0;
  memcpy(&value, &bits, sizeof(value));
  if (value == static_cast<float>(static_cast<int>(value)))
    snprintf(out, size, "%d", static_cast<int>(value));
  else
    snprintf(out, size, "%.1f", static_cast<double>(value));
  return true;
}
