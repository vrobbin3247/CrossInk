#include <cstdio>

#include "ReceiptAssets.h"
#include "ReceiptPage.h"

// Public Library of Small Hours: a borrowing card with date stamps and a pocket.
namespace receipt {
namespace {
constexpr int LEFT = 34;
constexpr int RIGHT = 446;
constexpr int PAGES_X = 336;
constexpr int MINUTES_X = 408;
constexpr int TITLE_WIDTH = 252;
constexpr int TABLE_TOP = 180;
constexpr int TABLE_BOTTOM = 408;

void table(const Page& page, const ReadingReceiptData& data) {
  page.fill(LEFT, TABLE_TOP, RIGHT - LEFT, 32);
  page.text(Face::Bold, 168, 203, tr(STR_LIB_TITLE), Align::Centre, false, TITLE_WIDTH);
  page.text(Face::Bold, PAGES_X, 203, tr(STR_LIB_PAGES), Align::Centre, false, 62);
  page.text(Face::Bold, MINUTES_X, 203, tr(STR_LIB_MIN), Align::Centre, false, 68);

  const Books today = booksOf(data);
  int y = TABLE_TOP + 32;
  for (size_t i = 0; i < ReceiptDay::SHOWN_BOOKS; ++i, y += 60) {
    if (i < today.count) {
      const auto& book = *today.top[i];
      const auto lines = page.wrap(Face::Bold, book.title, TITLE_WIDTH, 2);
      const int first = lines.size() > 1 ? y + 25 : y + 37;
      for (size_t line = 0; line < lines.size(); ++line) {
        page.text(Face::Bold, LEFT + 10, first + static_cast<int>(line) * 24, lines[line].c_str(), Align::Left, true,
                  TITLE_WIDTH);
      }
      char number[16];
      snprintf(number, sizeof(number), "%u", static_cast<unsigned>(book.pages));
      page.text(Face::Bold, PAGES_X, y + 38, number, Align::Centre);
      snprintf(number, sizeof(number), "%lu", minutesFor(book.seconds));
      page.text(Face::Bold, MINUTES_X, y + 38, number, Align::Centre);
    } else if (i == 0) {
      page.text(Face::Italic, LEFT + 10, y + 36, tr(STR_LIB_NOTHING), Align::Left, true, TITLE_WIDTH);
    }
    page.fill(LEFT, y + 59, RIGHT - LEFT, 1);
  }
  // One ruled blank line, then the total.
  page.fill(LEFT, y + 34, RIGHT - LEFT, 1);
  y += 34;
  page.text(Face::Bold, LEFT + 10, y + 30, tr(STR_LIB_TOTAL), Align::Left, true, TITLE_WIDTH);
  char number[16];
  snprintf(number, sizeof(number), "%u", pagesOf(data));
  page.text(Face::Bold, PAGES_X, y + 30, number, Align::Centre);
  snprintf(number, sizeof(number), "%lu", minutesFor(data.totalSeconds));
  page.text(Face::Bold, MINUTES_X, y + 30, number, Align::Centre);
  page.fill(LEFT, TABLE_BOTTOM - 1, RIGHT - LEFT, 3);
  for (const int x : {LEFT, 302, 370, RIGHT - 2}) page.fill(x, TABLE_TOP, 2, TABLE_BOTTOM - TABLE_TOP);
}

// The last six days of the streak, stamped like due dates.
void dateStamps(const Page& page, const ReadingReceiptData& data) {
  page.text(Face::Bold, LEFT, 548, tr(STR_LIB_STAMPED), Align::Left, true, 180);
  char line[48];
  countText(line, sizeof(line), data.streak, StrId::STR_LIB_VISIT_NONE, StrId::STR_LIB_VISIT_ONE,
            StrId::STR_LIB_VISITS_FORMAT);
  page.text(Face::Italic, RIGHT, 548, line, Align::Right, true, 200);

  struct Spot {
    int16_t x, y, degrees;
  };
  static constexpr Spot SPOTS[] = {{100, 584, 7},  {240, 580, -5}, {376, 586, 4},
                                   {108, 642, -8}, {246, 646, 6},  {374, 640, -3}};
  const int count = data.streak < 6 ? data.streak : 6;
  // A streak that has not reached today yet ends yesterday.
  const uint32_t last = readingStatsDayIndex(data.date) - (data.totalSeconds ? 0 : 1);
  for (int i = 0; i < count; ++i) {
    ReadingStatsDate date;
    if (!readingStatsDateFromDayIndex(last - (count - 1 - i), date)) continue;
    char stamped[24];
    formatReadingStatsShortDate(date, stamped, sizeof(stamped));
    for (char* c = stamped; *c; ++c) {
      if (*c >= 'a' && *c <= 'z') *c = static_cast<char>(*c - 'a' + 'A');
    }
    const StampLine lines[] = {{stamped, 8}};
    page.stamp(SPOTS[i].x, SPOTS[i].y, SPOTS[i].degrees, 116, 44, lines, 1);
  }
}

void pocket(const Page& page) {
  page.artAt(receipt_art::cat, 386, 693);
  const int xs[] = {20, 180, 240, 300, 460, 460, 20};
  const int ys[] = {706, 706, 736, 706, 706, 786, 786};
  page.polygon(xs, ys, 7, false);
  for (int i = 0; i < 7; ++i) page.line(xs[i], ys[i], xs[(i + 1) % 7], ys[(i + 1) % 7], 3);
  page.text(Face::Stamp, MIDDLE, 762, tr(STR_LIB_DUE), Align::Centre, true, 400);
  page.text(Face::Italic, MIDDLE, 781, tr(STR_LIB_FEES), Align::Centre);
}
}  // namespace

void drawLibrary(const Page& page, const ReadingReceiptData& data) {
  page.screen(false);
  page.fill(0, 0, PAGE_WIDTH, 118);
  page.art(receipt_art::libraryHeader, false);
  page.text(Face::Italic, 290, 105, tr(STR_LIB_QUIET), Align::Centre, false, 370);
  page.disc(MIDDLE, 119, 11, false);

  page.text(Face::Bold, LEFT, 156, tr(STR_LIB_BORROWER), Align::Left, true, 100);
  page.text(Face::Italic, LEFT + 108, 156, tr(STR_LIB_READER), Align::Left, true, 190);
  page.fill(LEFT + 106, 162, 196, 1);
  char date[32];
  dateLabel(date, sizeof(date), data.date);
  page.text(Face::Bold, RIGHT, 156, date, Align::Right, true, 130);

  table(page, data);

  page.text(Face::Bold, LEFT, 438, tr(STR_LIB_MARGIN));
  if (wordCountOf(data) == 0) {
    page.text(Face::Italic, LEFT + 8, 468, tr(STR_LIB_NO_MARGIN));
  } else {
    wordGrid(page, data, Face::Italic, MIDDLE, 466, 23, 134);
  }
  page.fill(LEFT, 521, RIGHT - LEFT, 1);

  dateStamps(page, data);
  pocket(page);
}
}  // namespace receipt
