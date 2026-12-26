#include "ReadingDashboard.h"

#include <Bitmap.h>
#include <Epub.h>
#include <Epub/BookMetadataCache.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Txt.h>
#include <Xtc.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "../reader/BookReadingStats.h"
#include "../reader/DailyReadingStats.h"
#include "../reader/EpubReaderUtils.h"
#include "../reader/GlobalReadingStats.h"
#include "../reader/ReadingStatsUtils.h"
#include "CrossPointSettings.h"
#include "RecentBookProgress.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "components/icons/listIcons.h"
#include "components/icons/readingStatsIcons.h"
#include "fontIds.h"

namespace ReadingDashboard {
namespace {
constexpr int kSideMargin = 20;
constexpr int kShelfGap = 16;
constexpr int kShelfBooks = kMaxBooks - 1;
constexpr int kCurrentCoverWidth = 116;
constexpr int kCurrentCoverHeight = 174;
constexpr int kCoverRadius = 6;
constexpr int kChartBarHeight = 100;
constexpr int kChartBarWidth = 39;
constexpr int kIconSize = 32;
constexpr int kShortcutRowHeight = 44;
constexpr int kSelectionThickness = 3;

// Vertical positions shared by draw() and thumbnail generation, so both use the
// same cover sizes on every screen. The rule* values are section dividers.
struct Layout {
  Rect cover;
  int ruleBook = 0;
  int statsTop = 0;
  int ruleStats = 0;
  int chartTop = 0;
  int baseline = 0;
  int dayTop = 0;
  int ruleChart = 0;
  Rect shelfCover;  // Leftmost slot; the others follow at slotStep.
  int slotStep = 0;
  int shelfBarTop = 0;
  int percentTop = 0;
  int ruleShelf = 0;
};

Layout layoutFor(const GfxRenderer& renderer, const Rect& area, const bool showStats) {
  const int tiny = renderer.getLineHeight(SMALL_FONT_ID);
  const int medium = renderer.getLineHeight(UI_10_FONT_ID);
  const int large = renderer.getLineHeight(UI_12_FONT_ID);
  Layout layout;
  layout.cover = Rect{area.x + kSideMargin, area.y + 11, kCurrentCoverWidth, kCurrentCoverHeight};
  layout.ruleBook = layout.cover.y + layout.cover.height + 14;
  layout.ruleChart = layout.ruleBook;
  if (showStats) {
    layout.statsTop = layout.ruleBook + 9;
    layout.ruleStats = layout.statsTop + tiny + large + 8;
    layout.chartTop = layout.ruleStats + 12;
    layout.baseline = layout.chartTop + kChartBarHeight;
    layout.dayTop = layout.baseline + 6;
    layout.ruleChart = layout.dayTop + tiny + 6;
  }

  layout.ruleShelf = area.y + area.height - kShortcutRowHeight - 1;
  layout.percentTop = layout.ruleShelf - tiny - 3;
  layout.shelfBarTop = layout.percentTop - kProgressBarHeight - 2;

  const int top = layout.ruleChart + 13;
  const int bottom = layout.shelfBarTop - 6;
  const int slotWidth = (area.width - 2 * kSideMargin - (kShelfBooks - 1) * kShelfGap) / kShelfBooks;
  const int height = std::max(0, std::min(bottom - top, slotWidth * 3 / 2));
  const int width = std::min(slotWidth, height * 2 / 3);
  layout.slotStep = slotWidth + kShelfGap;
  layout.shelfCover =
      Rect{area.x + kSideMargin + (slotWidth - width) / 2, top + (bottom - top - height) / 2, width, height};
  return layout;
}

Rect shelfSlot(const Layout& layout, const int index) {
  return Rect{layout.shelfCover.x + index * layout.slotStep, layout.shelfCover.y, layout.shelfCover.width,
              layout.shelfCover.height};
}

std::string thumbPath(const RecentBook& book, const int width, const int height) {
  if (FsHelpers::hasEpubExtension(book.path)) {
    return Epub(book.path, "/.crosspoint").getThumbBmpPath(width, height);
  }
  if (FsHelpers::hasXtcExtension(book.path)) {
    return Xtc(book.path, "/.crosspoint")
        .getThumbBmpPath(static_cast<uint16_t>(width), static_cast<uint16_t>(height));
  }
  return {};
}

// Draws the cover file cropped to fill the box. Returns false if it cannot be read.
bool drawCoverFile(GfxRenderer& renderer, const std::string& path, const Rect& box) {
  if (path.empty() || !Storage.exists(path.c_str())) return false;
  FsFile file;
  if (!Storage.openFileForRead("HOME", path, file)) return false;
  bool drawn = false;
  Bitmap bitmap(file);
  if (bitmap.parseHeaders() == BmpReaderError::Ok && bitmap.getWidth() > 0 && bitmap.getHeight() > 0) {
    const float sourceAspect = static_cast<float>(bitmap.getWidth()) / static_cast<float>(bitmap.getHeight());
    const float boxAspect = static_cast<float>(box.width) / static_cast<float>(box.height);
    const float cropX = sourceAspect > boxAspect ? 1.0f - boxAspect / sourceAspect : 0.0f;
    const float cropY = sourceAspect < boxAspect ? 1.0f - sourceAspect / boxAspect : 0.0f;
    drawn = renderer.drawBitmap(bitmap, box.x, box.y, box.width, box.height, cropX, cropY);
  }
  file.close();
  return drawn;
}

void drawRule(const GfxRenderer& renderer, const Rect& area, const int y) {
  renderer.drawLine(area.x + kSideMargin, y, area.x + area.width - kSideMargin - 1, y);
}

void drawDottedRow(GfxRenderer& renderer, const int left, const int right, const int y) {
  for (int x = left; x < right; x += 4) renderer.drawPixel(x, y);
}

void drawCentered(GfxRenderer& renderer, const int font, const int center, const int y, const char* text,
                  const EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  renderer.drawText(font, center - renderer.getTextWidth(font, text, style) / 2, y, text, true, style);
}

void drawRightAligned(GfxRenderer& renderer, const int font, const int right, const int y, const char* text) {
  renderer.drawText(font, right - renderer.getTextWidth(font, text), y, text);
}

// First UTF-8 character of a translated day name.
void dayInitial(const StrId id, char (&initial)[5]) {
  const char* name = I18n::getInstance().get(id);
  size_t bytes = name[0] != '\0' ? 1 : 0;
  while (bytes > 0 && bytes < 4 && (static_cast<uint8_t>(name[bytes]) & 0xC0) == 0x80) ++bytes;
  memcpy(initial, name, bytes);
  initial[bytes] = '\0';
}

void formatDuration(const uint32_t seconds, char* buffer, const size_t length) {
  if (seconds == 0) {
    snprintf(buffer, length, "0%s", tr(STR_STATS_MINUTE_SUFFIX));
  } else {
    formatCompactReadingDuration(seconds, buffer, length);
  }
}

void drawCurrentBook(GfxRenderer& renderer, const Rect& area, const Layout& layout, const RecentBook& book,
                     const Data& data) {
  drawCover(renderer, book, layout.cover);
  const int left = layout.cover.x + layout.cover.width + 16;
  const int right = area.x + area.width - kSideMargin;
  const int width = right - left;
  const int medium = renderer.getLineHeight(UI_10_FONT_ID);
  int y = layout.cover.y - 2;

  const int titleFont = renderer.filenameFontId(UI_12_FONT_ID);
  const char* title = book.title.empty() ? book.path.c_str() : book.title.c_str();
  for (const auto& line : renderer.wrappedText(titleFont, title, width, 2, EpdFontFamily::BOLD)) {
    renderer.drawText(titleFont, left, y, line.c_str(), true, EpdFontFamily::BOLD);
    y += renderer.getLineHeight(titleFont);
  }
  if (!book.author.empty()) {
    const int authorFont = renderer.filenameFontId(UI_10_FONT_ID);
    const auto author = renderer.truncatedText(authorFont, book.author.c_str(), width);
    renderer.drawText(authorFont, left, y, author.c_str());
  }

  const int chapterTop = layout.cover.y + layout.cover.height - renderer.getLineHeight(SMALL_FONT_ID);
  const int barTop = chapterTop - 8 - kProgressBarHeight;
  const int labelTop = barTop - 6 - medium;
  char text[48];
  if (data.progress[0] >= 0.0f) {
    const float percent = std::clamp(data.progress[0], 0.0f, 100.0f);
    snprintf(text, sizeof(text), tr(STR_PERCENT_READ_FORMAT), static_cast<int>(percent + 0.5f));
    renderer.drawText(UI_10_FONT_ID, left, labelTop, text, true, EpdFontFamily::BOLD);
    drawProgressBar(renderer, left, barTop, width, percent);
  }
  if (data.timeLeftSeconds != 0) {
    char duration[24];
    formatCompactReadingDuration(data.timeLeftSeconds, duration, sizeof(duration));
    snprintf(text, sizeof(text), tr(STR_TIME_LEFT_FORMAT), duration);
    drawRightAligned(renderer, SMALL_FONT_ID, right, labelTop + medium - renderer.getLineHeight(SMALL_FONT_ID), text);
  }
  if (data.chapter != 0) {
    snprintf(text, sizeof(text), tr(STR_CHAPTER_OF_FORMAT), static_cast<int>(data.chapter),
             static_cast<int>(data.chapterCount));
    renderer.drawText(SMALL_FONT_ID, left, chapterTop, text);
  }
}

void drawStats(GfxRenderer& renderer, const Rect& area, const Layout& layout, const Data& data) {
  char today[24];
  char week[24];
  char average[24];
  char streak[32];
  formatDuration(data.todaySeconds, today, sizeof(today));
  formatDuration(data.weekTotalSeconds, week, sizeof(week));
  if (data.hasAverage) {
    formatDuration(data.averageSeconds, average, sizeof(average));
  } else {
    snprintf(average, sizeof(average), "--");
  }
  snprintf(streak, sizeof(streak), "%u %s", static_cast<unsigned>(data.streakDays),
           data.streakDays == 1 ? tr(STR_STATS_DAY) : tr(STR_STATS_DAYS));

  const char* labels[] = {tr(STR_STATS_TODAY_LBL), tr(STR_STATS_THIS_WEEK), tr(STR_STATS_SEVEN_DAY_AVG_LBL),
                          tr(STR_STATS_STREAK_LBL)};
  const char* values[] = {today, week, average, streak};
  const int left = area.x + kSideMargin;
  const int right = area.x + area.width - kSideMargin;
  const int width = right - left;
  const int valueTop = layout.statsTop + renderer.getLineHeight(SMALL_FONT_ID);

  // Equal columns leave uneven gaps because the texts differ in width. Give each
  // column its text width plus the same share of the spare space instead.
  int content[4];
  int used = 0;
  for (int i = 0; i < 4; ++i) {
    content[i] = std::max(renderer.getTextWidth(SMALL_FONT_ID, labels[i]),
                          renderer.getTextWidth(UI_12_FONT_ID, values[i], EpdFontFamily::BOLD));
    used += content[i];
  }
  // Long translations fall back to equal, truncated columns.
  constexpr int minimumSpare = 32;
  if (width - used < minimumSpare) {
    std::fill(std::begin(content), std::end(content), width / 4);
    used = width / 4 * 4;
  }
  const int spare = width - used;

  int columnLeft = left;
  for (int i = 0; i < 4; ++i) {
    const int columnWidth = content[i] + spare * (i + 1) / 4 - spare * i / 4;
    const int center = columnLeft + columnWidth / 2;
    const auto label = renderer.truncatedText(SMALL_FONT_ID, labels[i], columnWidth - 4);
    const auto value = renderer.truncatedText(UI_12_FONT_ID, values[i], columnWidth - 4, EpdFontFamily::BOLD);
    drawCentered(renderer, SMALL_FONT_ID, center, layout.statsTop, label.c_str());
    drawCentered(renderer, UI_12_FONT_ID, center, valueTop, value.c_str(), EpdFontFamily::BOLD);
    if (i != 0) {
      for (int y = layout.statsTop; y < layout.ruleStats - 6; y += 4) renderer.drawPixel(columnLeft, y);
    }
    columnLeft += columnWidth;
  }
  drawRule(renderer, area, layout.ruleStats);

  drawDottedRow(renderer, left, right, layout.chartTop);
  drawDottedRow(renderer, left, right, layout.chartTop + kChartBarHeight / 2);
  renderer.drawLine(left, layout.baseline, right - 1, layout.baseline);

  constexpr StrId dayNames[] = {StrId::STR_STATS_MON, StrId::STR_STATS_TUE, StrId::STR_STATS_WED,
                                StrId::STR_STATS_THU, StrId::STR_STATS_FRI, StrId::STR_STATS_SAT,
                                StrId::STR_STATS_SUN};
  const uint32_t maximum = *std::max_element(data.weekSeconds.begin(), data.weekSeconds.end());
  const int barWidth = std::min(kChartBarWidth, width / 10);
  for (int i = 0; i < 7; ++i) {
    const int x = left + i * (width - barWidth) / 6;
    const int center = x + barWidth / 2;
    if (data.weekSeconds[i] != 0) {
      const int height = std::max(3, static_cast<int>(uint64_t(data.weekSeconds[i]) * kChartBarHeight / maximum));
      renderer.fillRoundedRect(x, layout.baseline - height, barWidth, height, 3, true, true, false, false,
                               Color::Black);
    } else {
      // A dashed stub marks a day with no reading, including days still to come.
      for (int dash = x; dash < x + barWidth; dash += 8) {
        renderer.drawLine(dash, layout.baseline - 7, std::min(dash + 4, x + barWidth - 1), layout.baseline - 7);
      }
    }
    renderer.drawLine(center, layout.baseline, center, layout.baseline + 3);
    char initial[5];
    dayInitial(dayNames[i], initial);
    drawCentered(renderer, SMALL_FONT_ID, center, layout.dayTop, initial);
  }
  drawRule(renderer, area, layout.ruleChart);
}

const freeink::Icon& iconFor(const Shortcut shortcut) {
  switch (shortcut) {
    case Shortcut::BrowseFiles:
      return icon_folder_32;
    case Shortcut::Library:
      return icon_landmark_32;
    case Shortcut::Flashcards:
      return icon_book_marked_32;
    case Shortcut::Plugins:
      return icon_puzzle_32;
    case Shortcut::ReadingStats:
      return icon_reading_stats_32;
    case Shortcut::FileTransfer:
      return icon_lyra_transfer_32;
    case Shortcut::Settings:
      return icon_lyra_settings_32;
  }
  return icon_folder_32;
}

void loadChapterPosition(const RecentBook& book, Data& data) {
  if (!FsHelpers::hasEpubExtension(book.path)) return;
  const std::string cachePath = Epub::resolveCachePathForFilePath(book.path, "/.crosspoint");
  EpubReaderUtils::Progress progress;
  if (!EpubReaderUtils::loadProgressPath(cachePath + "/progress.bin", progress, "HOME")) return;

  // Holds strings and file handles, so keep it off the small activity stack.
  auto metadata = makeUniqueNoThrow<BookMetadataCache>(cachePath);
  if (!metadata) {
    LOG_ERR("HOME", "Cannot allocate chapter metadata");
    return;
  }
  if (!metadata->load() || progress.spineIndex >= metadata->getSpineCount()) return;
  const int tocIndex = metadata->getSpineEntry(progress.spineIndex).tocIndex;
  if (tocIndex < 0 || tocIndex >= metadata->getTocCount()) return;
  data.chapter = static_cast<uint16_t>(tocIndex + 1);
  data.chapterCount = static_cast<uint16_t>(metadata->getTocCount());
}

uint32_t estimatedTimeLeft(const BookReadingStats& stats, const float progress) {
  if (progress >= 100.0f) return 0;
  if (stats.estimatedTimeLeftSeconds > 0) return stats.estimatedTimeLeftSeconds;
  // Same fallback as the Dashboard theme: scale the time spent by the share left.
  if (progress <= 0.0f || stats.totalReadingSeconds < 120) return 0;
  return static_cast<uint32_t>(static_cast<float>(stats.totalReadingSeconds) * (100.0f - progress) / progress + 0.5f);
}
}  // namespace

BookDetails bookDetails(const std::string& bookPath, const float progress) {
  const std::string cachePath = FsHelpers::hasEpubExtension(bookPath)
                                    ? Epub::resolveCachePathForFilePath(bookPath, "/.crosspoint")
                                : FsHelpers::hasXtcExtension(bookPath) ? Xtc(bookPath, "/.crosspoint").getCachePath()
                                                                       : Txt(bookPath, "/.crosspoint").getCachePath();
  BookDetails details;
  if (!Storage.exists(cachePath.c_str())) return details;
  RecentBook book;
  book.path = bookPath;
  Data data;
  loadChapterPosition(book, data);
  details.chapter = data.chapter;
  details.chapterCount = data.chapterCount;
  details.timeLeftSeconds = estimatedTimeLeft(BookReadingStats::load(cachePath), progress);
  return details;
}

void drawCover(GfxRenderer& renderer, const RecentBook& book, const Rect& box, const bool square) {
  if (box.width <= 0 || box.height <= 0) return;
  bool drawn = drawCoverFile(renderer, thumbPath(book, box.width, box.height), box);
  // Sizes other screens already cache. Used until this screen's own size exists.
  constexpr int fallbacks[][2] = {{151, 226}, {296, 468}, {126, 190}};
  for (const auto& size : fallbacks) {
    if (drawn) break;
    drawn = drawCoverFile(renderer, thumbPath(book, size[0], size[1]), box);
  }
  if (!drawn) {
    const char* title = book.title.empty() ? book.path.c_str() : book.title.c_str();
    const auto lines = renderer.wrappedText(UI_10_FONT_ID, title, box.width - 12, 4, EpdFontFamily::BOLD);
    const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
    int y = box.y + (box.height - lineHeight * static_cast<int>(lines.size())) / 2;
    for (const auto& line : lines) {
      const int width = renderer.getTextWidth(UI_10_FONT_ID, line.c_str(), EpdFontFamily::BOLD);
      renderer.drawText(UI_10_FONT_ID, box.x + (box.width - width) / 2, y, line.c_str(), true, EpdFontFamily::BOLD);
      y += lineHeight;
    }
  }
  if (square) {
    renderer.drawRect(box.x, box.y, box.width, box.height);
    return;
  }
  renderer.maskRoundedRectOutsideCorners(box.x, box.y, box.width, box.height, kCoverRadius, Color::White);
  renderer.drawRoundedRect(box.x, box.y, box.width, box.height, 1, kCoverRadius, true);
}

void drawSelectionFrame(GfxRenderer& renderer, const Rect& box, const bool square) {
  constexpr int offset = kSelectionThickness + 1;
  if (square) {
    renderer.drawRect(box.x - offset, box.y - offset, box.width + 2 * offset, box.height + 2 * offset,
                      kSelectionThickness, true);
    return;
  }
  renderer.drawRoundedRect(box.x - offset, box.y - offset, box.width + 2 * offset, box.height + 2 * offset,
                           kSelectionThickness, kCoverRadius + offset, true);
}

// Same flat bar as Lyra Carousel: solid for the part read, light dither for the rest.
void drawProgressBar(const GfxRenderer& renderer, const int x, const int y, const int width, const float percent) {
  renderer.fillRectDither(x, y, width, kProgressBarHeight, Color::LightGray);
  const int filled = static_cast<int>(width * std::clamp(percent, 0.0f, 100.0f) / 100.0f);
  if (filled > 0) renderer.fillRect(x, y, filled, kProgressBarHeight);
}

bool needsCover(const std::string& bookPath, const int width, const int height) {
  RecentBook book;
  book.path = bookPath;
  const std::string path = thumbPath(book, width, height);
  return !path.empty() && !Storage.exists(path.c_str()) && Storage.exists(bookPath.c_str());
}

void makeCover(GfxRenderer& renderer, const std::string& bookPath, const int width, const int height) {
  if (FsHelpers::hasEpubExtension(bookPath)) {
    Epub epub(bookPath, "/.crosspoint");
    if (epub.load(true, true, Epub::XLocationLoadMode::Skip) &&
        epub.generateThumbBmp(width, height, &renderer, SETTINGS.getReaderFontId())) {
      return;
    }
  } else {
    Xtc xtc(bookPath, "/.crosspoint");
    if (xtc.load() && xtc.generateThumbBmp(static_cast<uint16_t>(width), static_cast<uint16_t>(height))) return;
  }
  LOG_ERR("HOME", "Cannot make cover thumbnail: %s", bookPath.c_str());
}

Shortcuts shortcuts(const bool hasPlugins, const bool trackStats, const bool hasFlashcards) {
  Shortcuts result;
  const auto add = [&result](const Shortcut item) { result.items[result.count++] = item; };
  add(Shortcut::BrowseFiles);
  add(Shortcut::Library);
  if (hasFlashcards) add(Shortcut::Flashcards);
  if (hasPlugins) add(Shortcut::Plugins);
  if (trackStats) add(Shortcut::ReadingStats);
  add(Shortcut::FileTransfer);
  add(Shortcut::Settings);
  return result;
}

Data load(const std::vector<RecentBook>& books, const BookReadingStats& currentStats, const float currentProgress,
          const GlobalReadingStats& globalStats) {
  Data data;
  const int count = std::min(static_cast<int>(books.size()), kMaxBooks);
  for (int i = 1; i < count; ++i) {
    data.progress[i] = FsHelpers::hasEpubExtension(books[i].path)
                           ? RecentBookProgress::loadCachedEpubPercent(books[i])
                           : RecentBookProgress::loadPercent(books[i]);
  }
  if (count > 0) {
    data.progress[0] = currentProgress;
    data.timeLeftSeconds = estimatedTimeLeft(currentStats, currentProgress);
    loadChapterPosition(books[0], data);
  }

  ReadingStatsDateTime now;
  if (!getCurrentLocalDailyReadingDateTime(now)) return data;
  data.streakDays = globalStats.currentReadingStreak(&now.date);
  const uint32_t today = readingStatsDayIndex(now.date);
  const auto summary = DailyReadingStats::summarize(today);
  data.todaySeconds = summary.todaySeconds;
  data.averageSeconds = summary.sevenDayAverageSeconds;
  data.hasAverage = summary.hasSevenDayAverage;
  const uint32_t weekday = readingStatsDayOfWeekIndex(now.date);  // Monday = 0
  if (today < weekday) return data;
  for (uint32_t i = 0; i <= weekday; ++i) {
    if (DailyReadingStats::secondsFor(today - weekday + i, data.weekSeconds[i])) {
      data.weekTotalSeconds += data.weekSeconds[i];
    }
  }
  return data;
}

void drawHeader(const GfxRenderer& renderer, const Rect& header, const Rect& area) {
  renderer.fillRect(0, header.y, renderer.getScreenWidth(), header.height, false);
  // The status bar pads its bounds by 12 px; widen them so it ends on the margin.
  constexpr int statusPadding = 12;
  const Rect bounds{area.x + kSideMargin - statusPadding, header.y, area.width - 2 * (kSideMargin - statusPadding),
                    header.height};
  GUI.drawDisplayStatusBar(renderer, header.y, &bounds);
  drawRule(renderer, area, area.y - 4);
}

void draw(GfxRenderer& renderer, const Rect& area, const std::vector<RecentBook>& books, const Data& data,
          const Shortcuts& actions, const int selected) {
  const bool showStats = SETTINGS.shouldTrackReadingStats();
  const Layout layout = layoutFor(renderer, area, showStats);
  const int bookCount = std::min(static_cast<int>(books.size()), kMaxBooks);

  if (bookCount > 0) {
    drawCurrentBook(renderer, area, layout, books[0], data);
    if (selected == 0) drawSelectionFrame(renderer, layout.cover);
  } else {
    renderer.drawText(UI_12_FONT_ID, area.x + kSideMargin, layout.cover.y, tr(STR_NO_OPEN_BOOK));
  }
  drawRule(renderer, area, layout.ruleBook);
  if (showStats) drawStats(renderer, area, layout, data);

  for (int i = 1; i < bookCount; ++i) {
    const Rect slot = shelfSlot(layout, i - 1);
    drawCover(renderer, books[i], slot);
    if (selected == i) drawSelectionFrame(renderer, slot);
    if (data.progress[i] >= 0.0f) {
      const float progress = std::clamp(data.progress[i], 0.0f, 100.0f);
      drawProgressBar(renderer, slot.x, layout.shelfBarTop, slot.width, progress);
      char percent[8];
      snprintf(percent, sizeof(percent), "%d%%", static_cast<int>(progress + 0.5f));
      drawCentered(renderer, SMALL_FONT_ID, slot.x + slot.width / 2, layout.percentTop, percent);
    }
  }
  drawRule(renderer, area, layout.ruleShelf);

  const int column = (area.width - 2 * kSideMargin) / std::max(1, actions.count);
  const int centerY = (layout.ruleShelf + area.y + area.height) / 2;
  for (int i = 0; i < actions.count; ++i) {
    const int center = area.x + kSideMargin + i * column + column / 2;
    const bool focused = selected == bookCount + i;
    if (focused) renderer.fillRoundedRect(center - 22, centerY - 20, 44, 40, 8, Color::Black);
    drawLucideIcon(renderer, iconFor(actions.items[i]), center - kIconSize / 2, centerY - kIconSize / 2, !focused);
  }
}

bool generateMissingCovers(GfxRenderer& renderer, const Rect& area, const std::vector<RecentBook>& books) {
  const Layout layout = layoutFor(renderer, area, SETTINGS.shouldTrackReadingStats());
  bool shownProgress = false;
  const int count = std::min(static_cast<int>(books.size()), kMaxBooks);
  for (int i = 0; i < count; ++i) {
    const Rect box = i == 0 ? layout.cover : layout.shelfCover;
    const RecentBook& book = books[i];
    if (box.width <= 0 || box.height <= 0 || book.coverState == RecentBook::CoverState::Missing) continue;
    if (!needsCover(book.path, box.width, box.height)) continue;
    if (!shownProgress) GUI.drawPopup(renderer, tr(STR_LOADING));
    shownProgress = true;
    makeCover(renderer, book.path, box.width, box.height);
  }
  return shownProgress;
}

}  // namespace ReadingDashboard
