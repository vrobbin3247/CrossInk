// Reading Dashboard's Library: a 2x2 cover shelf over every book on the card,
// with reading-status filters, a Series tab and a card for the selected book. LibraryActivity still owns the index, menus and
// book actions; this file owns the shelf's rows, drawing and navigation.

#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryFileTypes.h>
#include <LibraryText.h>
#include <Logging.h>
#include <Memory.h>
#include <Txt.h>
#include <Xtc.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "LibraryActivity.h"
#include "activities/home/BookActions.h"
#include "activities/home/ReadingDashboard.h"
#include "activities/home/RecentBookProgress.h"
#include "activities/reader/ReadingStatsUtils.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
constexpr uint8_t kShelfDone = 101;  // Status values below this are percent read.
constexpr int kColumns = 2;
constexpr int kMargin = 20;
constexpr int kTitleBand = 34;  // "Library", the status bar and the rule.
constexpr int kChipHeight = 28;
constexpr int kChipMinPadding = 5;
constexpr int kChipMaxPadding = 9;
constexpr int kChipGap = 4;
constexpr int kRowGap = 10;
constexpr int kSideBarGap = 6;  // Between a cover and its vertical progress bar.
constexpr int kSideBarWidth = 10;
constexpr int kMinColumnGap = 40;
constexpr int kCardHeight = 90;
constexpr int kCardEdge = 8;  // The thick left edge.
constexpr int kFooterHeight = 32;
constexpr int kPageDots = 3;
constexpr int kSheetStep = 4;  // How far each sheet of a series stack sits behind.
constexpr int kStackInset = 2 * kSheetStep;

bool matchesShelfFilter(const uint8_t status, const int filter) {
  switch (filter) {
    case 1:
      return status > 0 && status < kShelfDone;
    case 2:
      return status == 0;
    case 3:
      return status == kShelfDone;
    default:
      return true;
  }
}

// Percent read, or kShelfDone. Books without a cache have never been opened, so
// this only reads progress files that exist.
uint8_t shelfStatusFor(const std::string& path) {
  if (BookActions::isBookCompletedForList(path)) return kShelfDone;
  RecentBook book;
  book.path = path;
  float percent = -1.0f;
  if (FsHelpers::hasEpubExtension(path)) {
    if (Storage.exists(Epub::resolveCachePathForFilePath(path, "/.crosspoint").c_str())) {
      percent = RecentBookProgress::loadCachedEpubPercent(book);
    }
  } else if (FsHelpers::hasXtcExtension(path)) {
    if (Storage.exists(Xtc(path, "/.crosspoint").getCachePath().c_str())) {
      percent = RecentBookProgress::loadPercent(book);
    }
  } else if (Storage.exists(Txt(path, "/.crosspoint").getCachePath().c_str())) {
    percent = RecentBookProgress::loadPercent(book);
  }
  if (percent < 0.5f) return 0;
  return static_cast<uint8_t>(std::min(100, static_cast<int>(percent + 0.5f)));
}

// Digits, '%' and '/' at 6x9, one row per byte. The smallest UI font is twice
// too wide to sit under a progress bar without pushing the covers apart.
constexpr int kTinyHeight = 9;
constexpr int kTinyWidth = 6;
constexpr int kTinyAdvance = 7;
constexpr char kTinyChars[] = "0123456789%/";
constexpr uint8_t kTinyGlyphs[][kTinyHeight] = {
    {0x1E, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x1E}, {0x0C, 0x1C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E},
    {0x1E, 0x33, 0x03, 0x03, 0x06, 0x0C, 0x18, 0x30, 0x3F}, {0x1E, 0x33, 0x03, 0x03, 0x0E, 0x03, 0x03, 0x33, 0x1E},
    {0x06, 0x0E, 0x1E, 0x36, 0x36, 0x3F, 0x06, 0x06, 0x06}, {0x3F, 0x30, 0x30, 0x3E, 0x03, 0x03, 0x03, 0x33, 0x1E},
    {0x1E, 0x33, 0x30, 0x30, 0x3E, 0x33, 0x33, 0x33, 0x1E}, {0x3F, 0x03, 0x03, 0x06, 0x06, 0x0C, 0x0C, 0x0C, 0x0C},
    {0x1E, 0x33, 0x33, 0x33, 0x1E, 0x33, 0x33, 0x33, 0x1E}, {0x1E, 0x33, 0x33, 0x33, 0x1F, 0x03, 0x03, 0x33, 0x1E},
    {0x38, 0x29, 0x3B, 0x06, 0x0C, 0x18, 0x37, 0x25, 0x07}, {0x03, 0x03, 0x06, 0x06, 0x0C, 0x18, 0x18, 0x30, 0x30}};

int tinyTextWidth(const char* text) {
  const int length = static_cast<int>(strlen(text));
  return length > 0 ? length * kTinyAdvance - (kTinyAdvance - kTinyWidth) : 0;
}

void drawTinyText(const GfxRenderer& renderer, int x, const int y, const char* text) {
  for (; *text != '\0'; ++text, x += kTinyAdvance) {
    const char* match = strchr(kTinyChars, *text);
    if (!match) continue;
    const uint8_t* rows = kTinyGlyphs[match - kTinyChars];
    for (int row = 0; row < kTinyHeight; ++row) {
      for (int column = 0; column < kTinyWidth; ++column) {
        if (rows[row] & (1 << (kTinyWidth - 1 - column))) renderer.drawPixel(x + column, y + row);
      }
    }
  }
}

// The sheets behind a series' front cover.
void drawStackSheets(GfxRenderer& renderer, const Rect& front, const int sheets) {
  for (int i = sheets; i > 0; --i) {
    const Rect sheet{front.x + i * kSheetStep, front.y - i * kSheetStep, front.width, front.height};
    renderer.fillRect(sheet.x, sheet.y, sheet.width, sheet.height, false);
    renderer.drawRect(sheet.x, sheet.y, sheet.width, sheet.height);
  }
  renderer.fillRect(front.x, front.y, front.width, front.height, false);
}

void drawBookCountBadge(GfxRenderer& renderer, const Rect& front, const int books) {
  char text[24];
  snprintf(text, sizeof(text), tr(STR_SHELF_BOOKS_FORMAT), books);
  const int width = renderer.getTextWidth(SMALL_FONT_ID, text) + 10;
  const int height = renderer.getLineHeight(SMALL_FONT_ID) + 2;
  const int x = front.x + front.width - width - 6;
  const int y = front.y + 6;
  renderer.fillRect(x - 2, y - 2, width + 4, height + 4, false);
  renderer.fillRect(x, y, width, height);
  renderer.drawText(SMALL_FONT_ID, x + 5, y + 1, text, false);
}

struct ShelfCard {
  const char* title;
  const RecentBook* book;  // The selected book, or the series' current one.
  uint8_t status;
  int seriesBooks;         // Non-zero when the card stands for a series.
  const char* bookNumber;  // In its series; empty when not shown.
};

// The panel under the covers that names the selection.
void drawShelfCard(GfxRenderer& renderer, const Rect& card, const ShelfCard& info) {
  renderer.fillRect(card.x, card.y, card.width, card.height);
  renderer.fillRect(card.x + kCardEdge, card.y + 2, card.width - kCardEdge - 2, card.height - 4, false);
  const int left = card.x + kCardEdge + 12;
  const int right = card.x + card.width - 14;
  const int tiny = renderer.getLineHeight(SMALL_FONT_ID);
  const uint8_t status = info.status;
  const bool done = status == kShelfDone;
  const int percent = done ? 100 : status;
  const int rowTop = card.y + 8;

  char value[8];
  snprintf(value, sizeof(value), "%d%%", percent);
  const int valueWidth = renderer.getTextWidth(SMALL_FONT_ID, value);
  renderer.drawText(SMALL_FONT_ID, right - valueWidth, rowTop + 1, value);

  char text[64] = "";
  if (!done && status > 0) {
    const auto details = ReadingDashboard::bookDetails(info.book->path, static_cast<float>(status));
    size_t length = 0;
    if (details.chapter != 0) {
      length = snprintf(text, sizeof(text), tr(STR_CHAPTER_OF_FORMAT), static_cast<int>(details.chapter),
                        static_cast<int>(details.chapterCount));
    }
    if (details.timeLeftSeconds != 0 && length < sizeof(text)) {
      char duration[24];
      char remaining[40];
      formatCompactReadingDuration(details.timeLeftSeconds, duration, sizeof(duration));
      snprintf(remaining, sizeof(remaining), tr(STR_TIME_LEFT_FORMAT), duration);
      snprintf(text + length, sizeof(text) - length, "%s%s", length ? " · " : "", remaining);
    }
  }
  const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, text);

  // Status badge, or the series and its size where the chapter leaves room.
  char seriesBadge[40] = "";
  const char* badge = done ? tr(STR_SHELF_BADGE_DONE)
                      : status > 0 ? tr(STR_SHELF_BADGE_READING)
                                   : tr(STR_SHELF_BADGE_UNREAD);
  if (info.seriesBooks > 0) {
    snprintf(seriesBadge, sizeof(seriesBadge), tr(STR_SHELF_BADGE_SERIES_FORMAT), info.seriesBooks);
    const bool fits = left + renderer.getTextWidth(SMALL_FONT_ID, seriesBadge) + 16 + 10 + textWidth + 14 <=
                      right - valueWidth;
    badge = fits ? seriesBadge : tr(STR_SHELF_BADGE_SERIES);
  }
  const int badgeWidth = renderer.getTextWidth(SMALL_FONT_ID, badge) + 16;
  renderer.fillRect(left, rowTop, badgeWidth, tiny + 2);
  renderer.drawText(SMALL_FONT_ID, left + 8, rowTop + 1, badge, false);

  if (text[0] != '\0') {
    const int room = right - valueWidth - 14 - (left + badgeWidth + 10);
    const auto shown = renderer.truncatedText(SMALL_FONT_ID, text, room);
    renderer.drawText(SMALL_FONT_ID, right - valueWidth - 14 - renderer.getTextWidth(SMALL_FONT_ID, shown.c_str()),
                      rowTop + 1, shown.c_str());
  }

  const int titleTop = rowTop + tiny + 4;
  const int titleFont = renderer.filenameFontId(UI_12_FONT_ID);
  const auto title = renderer.truncatedText(titleFont, info.title, right - left, EpdFontFamily::BOLD);
  renderer.drawText(titleFont, left, titleTop, title.c_str(), true, EpdFontFamily::BOLD);

  const int authorTop = card.y + card.height - tiny - 8;
  const int barWidth = (right - left) * 2 / 5;
  ReadingDashboard::drawProgressBar(renderer, right - barWidth,
                                    authorTop + (tiny - ReadingDashboard::kProgressBarHeight) / 2, barWidth,
                                    static_cast<float>(percent));
  int authorRight = right - barWidth - 12;
  if (info.bookNumber[0] != '\0') {
    char number[24];
    snprintf(number, sizeof(number), tr(STR_SHELF_BOOK_NUMBER_FORMAT), info.bookNumber);
    const int numberLeft = right - barWidth - 8 - renderer.getTextWidth(SMALL_FONT_ID, number);
    renderer.drawText(SMALL_FONT_ID, numberLeft, authorTop, number);
    authorRight = numberLeft - 12;
  }
  const int authorFont = renderer.filenameFontId(SMALL_FONT_ID);
  const auto author = renderer.truncatedText(authorFont, info.book->author.c_str(), authorRight - left);
  renderer.drawText(authorFont, left, authorTop, author.c_str());
}
}  // namespace

void LibraryActivity::buildShelf() {
  shelfOrdinals.reset();
  shelfStatus.reset();
  shelfTotal = 0;
  std::fill(std::begin(shelfCounts), std::end(shelfCounts), 0);
  shelfCoverPage = shelfLoadingPage = -1;
  resetShelfSeries();
  if (!index.isOpen() || index.bookCount() == 0) return;

  const uint16_t total = index.bookCount();
  // Three bytes per book: 6 KiB for a 2,000-book card.
  shelfOrdinals = makeUniqueNoThrow<uint16_t[]>(total);
  shelfStatus = makeUniqueNoThrow<uint8_t[]>(total);
  auto folderOffsets = makeUniqueNoThrow<uint32_t[]>(library::LibraryIndexFile::FOLDER_CHECKPOINT_COUNT);
  uint16_t folderStride = 0;
  if (!shelfOrdinals || !shelfStatus || !folderOffsets ||
      !index.buildFolderCheckpoints(folderOffsets.get(), folderStride)) {
    LOG_ERR("LIB", "Cannot prepare Library shelf");
    shelfOrdinals.reset();
    shelfStatus.reset();
    filterFailed = true;
    return;
  }

  // "Recent" lists the reading history first, then everything else newest first.
  const bool recentFirst = sort == Sort::RecentlyRead;
  uint16_t history[RecentBooksStore::MAX_RECENT_BOOKS];
  size_t historyCount = 0;
  if (recentFirst) {
    constexpr size_t batch = library::LibraryIndexFile::MAX_IDENTITY_LOOKUPS;
    library::BookIdentity identities[batch];
    uint16_t rows[batch];
    const auto& books = RECENT_BOOKS.getBooks();
    for (size_t start = 0; start < books.size(); start += batch) {
      const size_t count = std::min(batch, books.size() - start);
      for (size_t i = 0; i < count; ++i) {
        const auto& path = books[start + i].path;
        identities[i] = {library::clixPathHash(path.data(), path.size()), 0};
      }
      if (!index.recentRowsFor(identities, count, rows)) break;
      for (size_t i = 0; i < count && historyCount < RecentBooksStore::MAX_RECENT_BOOKS; ++i) {
        if (rows[i] == UINT16_MAX) continue;
        const uint16_t ordinal = index.ordinalForRow(library::SortOrder::RecentAsc, rows[i]);
        if (ordinal != UINT16_MAX) history[historyCount++] = ordinal;
      }
    }
  }

  uint16_t candidates = 0;
  for (size_t i = 0; i < historyCount && candidates < total; ++i) shelfOrdinals[candidates++] = history[i];
  const auto order = recentFirst ? library::SortOrder::RecentDesc : indexOrder();
  for (uint16_t row = 0; row < total && candidates < total; ++row) {
    const uint16_t ordinal = index.ordinalForRow(order, row);
    if (ordinal == UINT16_MAX || std::find(history, history + historyCount, ordinal) != history + historyCount) continue;
    shelfOrdinals[candidates++] = ordinal;
  }
  if (recentFirst && !descending) std::reverse(shelfOrdinals.get(), shelfOrdinals.get() + candidates);

  const std::string needle = library::fold(query);
  const uint8_t visibleTypes = (SETTINGS.libraryShowEpub ? library::FileEpub : 0) |
                               (SETTINGS.libraryShowXtc ? library::FileXtc : 0) |
                               (SETTINGS.libraryShowTxt ? library::FileTxt : 0) |
                               (SETTINGS.libraryShowMarkdown ? library::FileMarkdown : 0);
  std::string title;
  std::string author;
  std::string path;
  std::string folded;
  for (uint16_t i = 0; i < candidates; ++i) {
    if ((i & 15) == 15) delay(1);
    library::ClixRecord record{};
    if (!index.readRecord(shelfOrdinals[i], record) ||
        !index.readPath(record, path, folderOffsets.get(), folderStride)) {
      LOG_ERR("LIB", "Cannot read Library shelf row");
      filterFailed = true;
      break;
    }
    if ((library::fileTypeFor(path) & visibleTypes) == 0) continue;
    if (!needle.empty()) {
      if (!index.readDisplayText(record, title, author)) continue;
      title.push_back(' ');
      title.append(author);
      library::foldInto(title, folded);
      if (!library::matchesQuery(folded, needle)) continue;
    }
    const uint8_t status = shelfStatusFor(path);
    if (status == kShelfDone && SETTINGS.libraryHideFinishedBooks) continue;
    // Compact in place: shelfTotal never passes i.
    shelfOrdinals[shelfTotal] = shelfOrdinals[i];
    shelfStatus[shelfTotal++] = status;
    for (int filter = 0; filter < SHELF_STATUS_FILTERS; ++filter) {
      if (matchesShelfFilter(status, filter)) ++shelfCounts[filter];
    }
  }
  if (shelfFilter == ShelfFilter::Series) buildShelfSeries();
}

// Position in the shelf arrays of the row-th book under the active filter.
int LibraryActivity::shelfEntry(int row) const {
  if (shelfFilter == ShelfFilter::Series) {
    if (row < 0 || row >= shelfRowCount()) return -1;
    if (openSeries >= 0) return shelfSeriesMembers[shelfSeries[openSeries].first + row];
    const ShelfSeries& series = shelfSeries[row];
    return shelfSeriesMembers[series.first + series.current];
  }
  for (int i = 0; i < shelfTotal; ++i) {
    if (matchesShelfFilter(shelfStatus[i], static_cast<int>(shelfFilter)) && row-- == 0) return i;
  }
  return -1;
}

bool LibraryActivity::handleShelfInput(const LibraryInputBuffer::Event& input) {
  using Type = LibraryInputBuffer::Type;
  const int count = rowCount();
  const int row = selection - CONTROL_COUNT;
  const auto focusRow = [this](const int next) {
    shelfFocus = ShelfFocus::Books;
    selection = CONTROL_COUNT + next;
    requestUpdate();
  };
  const auto focusSection = [this](const ShelfFocus section) {
    shelfFocus = section;
    requestUpdate();
  };
  // A series with several books opens into its own list; Back returns.
  const bool onStack = shelfFilter == ShelfFilter::Series && openSeries < 0 &&
                       shelfFocus == ShelfFocus::Books && row >= 0 &&
                       row < count && shelfSeries[row].size > 1;
  const bool onTabs = shelfFocus == ShelfFocus::Tabs;
  const bool onSort = shelfFocus == ShelfFocus::Sort;
  const int pageStart = std::max(0, row) / SHELF_PAGE * SHELF_PAGE;

  // Next and Previous come from touch readers, whose side keys step through the
  // books: Up from a page's first book reaches the tabs, and Down returns.
  switch (input.type) {
    case Type::SectionNext:
    case Type::SectionPrevious: {
      const int step = input.type == Type::SectionNext ? 1 : SHELF_SECTIONS - 1;
      int section = (static_cast<int>(shelfFocus) + step) % SHELF_SECTIONS;
      // An empty list has no books to stop on.
      if (count == 0 && section == static_cast<int>(ShelfFocus::Books)) section = (section + step) % SHELF_SECTIONS;
      focusSection(static_cast<ShelfFocus>(section));
      return true;
    }
    case Type::Next:
      if (count == 0)
        focusSection(ShelfFocus::Tabs);
      else if (onTabs)
        focusRow(pageStart);
      else
        focusRow(row + 1 < count ? row + 1 : 0);
      return true;
    case Type::Previous:
      if (onTabs) {
        if (count > 0) focusRow(pageStart > 0 ? pageStart - 1 : count - 1);
      } else if (row == pageStart) {
        focusSection(ShelfFocus::Tabs);
      } else {
        focusRow(row - 1);
      }
      return true;
    case Type::NextPage:
      if (count > 0) focusRow(ButtonNavigator::nextPageIndex(row, count, SHELF_PAGE));
      return true;
    case Type::PreviousPage:
      if (count > 0) focusRow(ButtonNavigator::previousPageIndex(row, count, SHELF_PAGE));
      return true;
    case Type::LeftLongPress:
    case Type::RightLongPress: {
      // From a book, land on the new tab's first book rather than its tab.
      const int step = input.type == Type::RightLongPress ? 1 : SHELF_FILTERS - 1;
      selectShelfTab(static_cast<ShelfFilter>((static_cast<int>(shelfFilter) + step) % SHELF_FILTERS));
      if (!onTabs && rowCount() > 0) shelfFocus = ShelfFocus::Books;
      return true;
    }
    case Type::LeftRelease:
    case Type::RightRelease: {
      if (onSort) return false;  // Sort, or Menu.
      const bool right = input.type == Type::RightRelease;
      if (onTabs) {
        const int step = right ? 1 : SHELF_FILTERS - 1;
        selectShelfTab(static_cast<ShelfFilter>((static_cast<int>(shelfFilter) + step) % SHELF_FILTERS));
      } else if (count > 0) {
        focusRow((row + (right ? 1 : count - 1)) % count);
      }
      return true;
    }
    case Type::ConfirmRelease:
    case Type::ConfirmLongPress:
      if (!onTabs && !onStack && !onSort) return false;  // Open the book, or show its actions.
      pendingInput.clear();
      if (input.type == Type::ConfirmLongPress) {
        ignoreConfirmRelease = mappedInput.isPressed(MappedInputManager::Button::Confirm);
      }
      if (onSort)
        openSortPicker();
      else if (onStack)
        showShelfSeries(row);
      else if (count > 0)
        focusRow(pageStart);
      return true;
    case Type::BackRelease:
      if (openSeries < 0) return false;
      pendingInput.clear();
      showShelfSeries(-1);
      return true;
    default:
      return false;
  }
}

void LibraryActivity::selectShelfTab(const ShelfFilter filter) {
  shelfFilter = filter;
  shelfFocus = ShelfFocus::Tabs;
  openSeries = -1;
  openSeriesName.clear();
  if (filter == ShelfFilter::Series && !shelfSeriesBuilt) buildShelfSeries();
  selection = CONTROL_COUNT;
  shelfCoverPage = shelfLoadingPage = -1;
  requestUpdate();
}

const char* LibraryActivity::shelfSortLabel() const {
  switch (sort) {
    case Sort::RecentlyRead:
      return tr(STR_SHELF_SORT_RECENT);
    case Sort::AuthorLast:
    case Sort::AuthorFirst:
      return tr(STR_SHELF_SORT_AUTHOR);
    case Sort::DateAdded:
      return tr(STR_SHELF_SORT_ADDED);
    default:
      return sortLabel();
  }
}

void LibraryActivity::renderShelf() {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  // Same status bar position as Home.
  const int top = metrics.homeTopPadding + UITheme::getHeaderRect(renderer, 0).y - metrics.topPadding;
  const Rect header = UITheme::getHeaderRect(renderer, metrics.homeTopPadding);
  const Rect area{safe.x, top, safe.width, std::max(0, safe.y + safe.height - top)};

  const int left = area.x + kMargin;
  const int right = area.x + area.width - kMargin;
  const int tiny = renderer.getLineHeight(SMALL_FONT_ID);

  // "Library", with the reader's status bar in the space beside it.
  // Inside a series, its name takes the heading.
  std::string seriesName;
  if (openSeries >= 0) readShelfSeriesName(shelfSeriesMembers[shelfSeries[openSeries].first], seriesName);
  const auto heading = renderer.truncatedText(UI_12_FONT_ID, openSeries >= 0 ? seriesName.c_str() : tr(STR_LIBRARY),
                                              (right - left) * 7 / 10, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, left, header.y - 2, heading.c_str(), true, EpdFontFamily::BOLD);
  const int headingEnd = left + renderer.getTextWidth(UI_12_FONT_ID, heading.c_str(), EpdFontFamily::BOLD) + 16;
  constexpr int statusPadding = 12;  // The status bar pads its bounds.
  const Rect statusBounds{headingEnd - statusPadding, header.y, right - headingEnd + 2 * statusPadding, header.height};
  GUI.drawDisplayStatusBar(renderer, header.y, &statusBounds);
  const int titleRule = header.y + kTitleBand;
  renderer.fillRect(left, titleRule, right - left, 2);

  // Tabs, with the sort method on the right.
  const char* chipLabels[SHELF_FILTERS] = {tr(STR_SHELF_ALL), tr(STR_SHELF_READING), tr(STR_SHELF_UNREAD),
                                           tr(STR_SHELF_DONE), tr(STR_LIBRARY_SERIES)};
  const int chipTop = titleRule + 9;
  int labelWidths[SHELF_FILTERS];
  int textWidth = 0;
  for (int i = 0; i < SHELF_FILTERS; ++i) {
    labelWidths[i] = renderer.getTextWidth(SMALL_FONT_ID, chipLabels[i]);
    textWidth += labelWidths[i];
  }
  // "Sorted: Recent" on one line, or on two where the tabs leave less room.
  const char* sortName = shelfSortLabel();
  char sorted[64];
  char sortedPrefix[48];
  snprintf(sorted, sizeof(sorted), tr(STR_SHELF_SORTED_FORMAT), sortName);
  snprintf(sortedPrefix, sizeof(sortedPrefix), tr(STR_SHELF_SORTED_FORMAT), "");
  for (size_t end = strlen(sortedPrefix); end > 0 && sortedPrefix[end - 1] == ' '; --end) sortedPrefix[end - 1] = '\0';
  const int sortNameWidth = renderer.getTextWidth(SMALL_FONT_ID, sortName);
  const int prefixWidth = renderer.getTextWidth(SMALL_FONT_ID, sortedPrefix);
  const int spare = right - left - textWidth - SHELF_FILTERS * kChipGap - std::max(sortNameWidth, prefixWidth) - 2;
  const int padding = std::clamp(spare / (2 * SHELF_FILTERS), kChipMinPadding, kChipMaxPadding);
  int chipLeft = left;
  for (int i = 0; i < SHELF_FILTERS; ++i) {
    const int width = labelWidths[i] + 2 * padding;
    const bool active = i == static_cast<int>(shelfFilter);
    if (active)
      renderer.fillRect(chipLeft, chipTop, width, kChipHeight);
    else
      renderer.drawRect(chipLeft, chipTop, width, kChipHeight);
    renderer.drawText(SMALL_FONT_ID, chipLeft + padding, chipTop + (kChipHeight - tiny) / 2, chipLabels[i], !active);
    if (i == static_cast<int>(shelfFilter) && shelfFocus == ShelfFocus::Tabs)
      renderer.drawRect(chipLeft - 4, chipTop - 4, width + 8, kChipHeight + 8, 2, true);
    chipLeft += width + kChipGap;
  }
  const int sortRoom = right - chipLeft;
  const int sortedWidth = renderer.getTextWidth(SMALL_FONT_ID, sorted);
  if (sortedWidth <= sortRoom) {
    renderer.drawText(SMALL_FONT_ID, right - sortedWidth, chipTop + (kChipHeight - tiny) / 2, sorted);
  } else if (std::max(sortNameWidth, prefixWidth) <= sortRoom) {
    const int lineTop = chipTop + kChipHeight / 2 - tiny - 2;  // Room for the focus frame below.
    renderer.drawText(SMALL_FONT_ID, right - prefixWidth, lineTop, sortedPrefix);
    renderer.drawText(SMALL_FONT_ID, right - sortNameWidth, lineTop + tiny, sortName);
  }
  if (shelfFocus == ShelfFocus::Sort) {
    const int width = sortedWidth <= sortRoom ? sortedWidth : std::max(sortNameWidth, prefixWidth);
    renderer.drawRect(right - width - 6, chipTop - 6, width + 12, kChipHeight + 12, 2, true);
  }
  const int chipRule = chipTop + kChipHeight + 7;
  renderer.fillRect(left, chipRule, right - left, 1);

  // Two rows of two covers, each with a progress bar up its right side.
  const int footerTop = area.y + area.height - kFooterHeight;
  const Rect card{left, footerTop - 8 - kCardHeight, right - left, kCardHeight};
  // Each cover has a bar beside it. Covers may be a little wider than 2:3,
  // trimmed top and bottom, so that two of them fill the page.
  const int side = kSideBarGap + kSideBarWidth;
  const int gridRoom = card.y - 22 - chipRule;
  const int rowRoom = std::max(0, (gridRoom - kRowGap) / kColumns);
  const int coverWidth = std::min((right - left - kMinColumnGap) / kColumns - side, rowRoom * 7 / 10);
  const int coverHeight = std::min(rowRoom, coverWidth * 3 / 2);
  const int gridTop = chipRule + 11 + std::max(0, gridRoom - kColumns * coverHeight - kRowGap) / 2;
  shelfCoverWidth = coverWidth;
  shelfCoverHeight = coverHeight;

  const int count = rowCount();
  const int selected = std::clamp(selection - CONTROL_COUNT, 0, std::max(0, count - 1));
  const int page = selected / SHELF_PAGE;
  const int first = page * SHELF_PAGE;
  const int last = std::min(count, first + SHELF_PAGE);
  const bool seriesTab = shelfFilter == ShelfFilter::Series;
  const bool seriesList = seriesTab && openSeries < 0;
  if (count == 0) {
    const char* message = scanFailed || filterFailed ? I18N.get(scanFailureText)
                          : seriesTab                ? tr(STR_SHELF_NO_SERIES)
                          : hasActiveFilter() || shelfFilter != ShelfFilter::All ? tr(STR_LIBRARY_NO_RESULTS)
                                                                                 : tr(STR_LIBRARY_EMPTY);
    renderer.drawCenteredText(UI_10_FONT_ID, (gridTop + footerTop) / 2, message);
  }
  for (int row = first; row < last; ++row) {
    if (!readBook(row, rowScratch)) continue;
    const int slot = row - first;
    // The right column's bar ends on the margin.
    const Rect box{slot % kColumns == 0 ? left : right - side - coverWidth,
                   gridTop + (slot / kColumns) * (coverHeight + kRowGap), coverWidth, coverHeight};
    const int books = seriesList ? shelfSeries[row].size : 0;
    // Series covers are a little smaller so a stack fits the same space.
    const int inset = seriesList ? kStackInset : 0;
    const Rect front{box.x, box.y + inset, box.width - inset, box.height - inset};
    if (books > 1) drawStackSheets(renderer, front, std::min(books - 1, kStackInset / kSheetStep));
    ReadingDashboard::drawCover(renderer, rowScratch, front, true);
    if (books > 1) drawBookCountBadge(renderer, front, books);
    if (row == selected && shelfFocus == ShelfFocus::Books) ReadingDashboard::drawSelectionFrame(renderer, books > 1 ? box : front, true);

    const int entry = shelfEntry(row);
    const uint8_t status = entry < 0 ? 0 : shelfStatus[entry];
    // A series shows how far into it the current book is; a book, its percent.
    int done = status == kShelfDone ? 100 : status;
    int whole = 100;
    char label[16];
    if (books > 1) {
      done = shelfSeries[row].current + 1;
      whole = books;
      snprintf(label, sizeof(label), "%d/%d", done, whole);
    } else {
      snprintf(label, sizeof(label), "%d%%", done);
    }
    const int barLeft = box.x + box.width + kSideBarGap;
    const int barHeight = front.height - kTinyHeight - 4;
    const int filled = barHeight * done / whole;
    renderer.fillRectDither(barLeft, front.y, kSideBarWidth, barHeight, Color::LightGray);
    if (filled > 0) renderer.fillRect(barLeft, front.y + barHeight - filled, kSideBarWidth, filled);

    const int labelWidth = tinyTextWidth(label);
    const int labelLeft = std::max(box.x + box.width + 2, barLeft + (kSideBarWidth - labelWidth) / 2);
    drawTinyText(renderer, std::min(labelLeft, renderer.getScreenWidth() - labelWidth - 2),
                 box.y + box.height - kTinyHeight, label);
  }

  if (count > 0 && readBook(selected, rowScratch)) {
    const int entry = shelfEntry(selected);
    const int books = seriesList ? shelfSeries[selected].size : 0;
    char number[12] = "";
    std::string name;
    if (seriesTab && (books > 1 || openSeries >= 0) && !readShelfSeriesNumber(entry, number, sizeof(number))) {
      snprintf(number, sizeof(number), "%d", (books > 1 ? shelfSeries[selected].current : selected) + 1);
    }
    if (books > 1) readShelfSeriesName(entry, name);
    drawShelfCard(renderer, card,
                  {books > 1 ? name.c_str() : rowScratch.title.c_str(), &rowScratch,
                   entry < 0 ? static_cast<uint8_t>(0) : shelfStatus[entry], books > 1 ? books : 0, number});
  }

  // Dotted rule, the range shown, page dots and the page number.
  for (int x = left; x < right; x += 6) renderer.drawPixel(x, footerTop);
  const int footerText = footerTop + (kFooterHeight - tiny) / 2;
  const int pages = std::max(1, (count + SHELF_PAGE - 1) / SHELF_PAGE);
  if (count > 0) {
    char shown[64];
    snprintf(shown, sizeof(shown), "%d/%d", last, count);
    // While searching, the term leads the count.
    if (!query.empty()) {
      const auto term = renderer.truncatedText(SMALL_FONT_ID, query.c_str(), (right - left) / 4);
      snprintf(shown, sizeof(shown), "%s · %d/%d", term.c_str(), last, count);
    }
    renderer.drawText(SMALL_FONT_ID, left, footerText, scanFailed ? I18N.get(scanFailureText) : shown);
    char pageLabel[16];
    snprintf(pageLabel, sizeof(pageLabel), "%d/%d", page + 1, pages);
    renderer.drawText(SMALL_FONT_ID, right - renderer.getTextWidth(SMALL_FONT_ID, pageLabel), footerText, pageLabel);
  }
  // Three dots stand for first, somewhere in between, and last.
  if (pages > 1 && !scanFailed) {
    constexpr int dot = 9;
    constexpr int step = 16;
    const int dots = std::min(pages, kPageDots);
    const int active = page == 0 ? 0 : (page == pages - 1 ? dots - 1 : 1);
    int x = area.x + (area.width - (dots * step - (step - dot))) / 2;
    const int y = footerTop + (kFooterHeight - dot) / 2;
    for (int i = 0; i < dots; ++i, x += step) {
      if (i == active)
        renderer.fillRect(x, y, dot, dot);
      else
        renderer.drawRect(x, y, dot, dot);
    }
  }

  uiReady = false;
  if (actionPopup.processRender(renderer, mappedInput)) return;
  const bool onSort = shelfFocus == ShelfFocus::Sort;
  const char* confirmLabel = onSort       ? tr(STR_SELECT)
                             : count == 0 ? ""
                             : shelfFocus == ShelfFocus::Tabs ? tr(STR_SELECT)
                                                              : tr(STR_OPEN);
  const auto labels =
      mappedInput.mapLabels(mappedInput.withBackArrow(query.empty() && openSeries < 0 ? tr(STR_HOME) : tr(STR_BACK)),
                            confirmLabel,
                            onSort ? tr(STR_SORT) : tr(STR_DIR_LEFT), onSort ? tr(STR_MENU) : tr(STR_DIR_RIGHT));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  if (pendingCacheDeletedFeedback) {
    GUI.drawPopup(renderer, tr(STR_BOOK_CACHE_DELETED));
  } else {
    renderer.displayBuffer();
  }
}

// One thumbnail per loop pass so button presses are handled between them; the
// page repaints once when all four are ready.
void LibraryActivity::loadShelfCovers() {
  if (shelfCoverWidth <= 0 || shelfCoverHeight <= 0 || rowCount() == 0) return;
  const int page = std::max(0, selection - CONTROL_COUNT) / SHELF_PAGE;
  if (page == shelfCoverPage) return;
  if (page != shelfLoadingPage) {
    shelfLoadingPage = page;
    shelfLoadingSlot = 0;
    shelfCoverAdded = false;
  }
  const int inset = shelfFilter == ShelfFilter::Series && openSeries < 0 ? kStackInset : 0;
  const int width = shelfCoverWidth - inset;
  const int height = shelfCoverHeight - inset;
  const int row = page * SHELF_PAGE + shelfLoadingSlot;
  if (shelfLoadingSlot < SHELF_PAGE && row < rowCount()) {
    ++shelfLoadingSlot;
    RecentBook book;
    if (readBook(row, book) && ReadingDashboard::needsCover(book.path, width, height)) {
      ReadingDashboard::makeCover(renderer, book.path, width, height);
      shelfCoverAdded = true;
    }
    return;
  }
  shelfCoverPage = page;
  if (shelfCoverAdded) requestUpdate();
}
