#include <cstdio>

#include "ReceiptAssets.h"
#include "ReceiptPage.h"

// The Moon's Tab: the night's reading charged to the moon, looked-up words as a constellation.
namespace receipt {
namespace {
constexpr int LEFT = 66;
constexpr int RIGHT = 414;

void sky(const Page& page) {
  page.screen(true);
  page.speckle(150, false);
  struct Star {
    int16_t x, y;
    bool large;
  };
  static constexpr Star STARS[] = {{40, 70, true},    {96, 30, false},  {430, 56, true},
                                   {26, 330, false},  {458, 270, true}, {20, 620, true},
                                   {456, 560, false}, {44, 762, false}, {438, 748, true}};
  for (const auto& star : STARS) {
    page.artAt(star.large ? receipt_art::spark18 : receipt_art::spark12, star.x, star.y, false);
  }
  page.art(receipt_art::moonSky, false);
}

void books(const Page& page, const ReadingReceiptData& data) {
  const Books today = booksOf(data);
  if (today.count == 0) {
    page.text(Face::Bold, MIDDLE, 318, tr(STR_MOON_CLEAR), Align::Centre);
    page.text(Face::Italic, MIDDLE, 346, tr(STR_MOON_WAIT), Align::Centre);
    return;
  }
  for (size_t i = 0; i < today.count; ++i) {
    const auto& book = *today.top[i];
    const int y = 292 + static_cast<int>(i) * 58 + (today.count == 1 ? 29 : 0);
    page.text(Face::Bold, LEFT, y, book.title, Align::Left, true, RIGHT - LEFT);
    char detail[64];
    countText(detail, sizeof(detail), book.pages, StrId::STR_MOON_NO_PAGE, StrId::STR_MOON_PAGE_ONE,
              StrId::STR_MOON_PAGES_FORMAT);
    char minutes[24];
    minutesText(minutes, sizeof(minutes), book.seconds);
    page.leader(LEFT, RIGHT, y + 26, Face::Italic, detail, Face::Bold, minutes);
  }
}

void total(const Page& page, const ReadingReceiptData& data) {
  char line[96];
  snprintf(line, sizeof(line), "%lu", minutesFor(data.totalSeconds));
  page.text(Face::Numeral, MIDDLE, 458, line, Align::Centre);
  countText(line, sizeof(line), pagesOf(data), StrId::STR_MOON_PAID_NONE, StrId::STR_MOON_PAID_ONE,
            StrId::STR_MOON_PAID_FORMAT);
  page.text(Face::Italic, MIDDLE, 487, line, Align::Centre);
  for (const int side : {-1, 1}) {
    page.artAt(receipt_art::spark18, MIDDLE + side * 92, 434);
    page.artAt(receipt_art::spark12, MIDDLE + side * 118, 452);
  }
}

void constellation(const Page& page, const ReadingReceiptData& data) {
  page.fill(LEFT - 6, 504, RIGHT - LEFT + 12, 108);
  const int count = wordCountOf(data);
  if (count > 3) {
    wordGrid(page, data, Face::Italic, MIDDLE, 536 + (3 - wordRows(count)) * 14, 28, 116, false);
    return;
  }
  static constexpr int16_t XS[] = {102, 178, 242, 316, 380};
  static constexpr int16_t YS[] = {558, 524, 568, 532, 562};
  for (int i = 0; i + 1 < 5; ++i) page.line(XS[i], YS[i], XS[i + 1], YS[i + 1], 1, false);
  for (int i = 0; i < 5; ++i) {
    page.artAt(i % 2 == 0 ? receipt_art::spark12 : receipt_art::spark18, XS[i], YS[i], false);
  }
  if (count == 0) {
    page.text(Face::Italic, MIDDLE, 598, tr(STR_MOON_NO_WORDS), Align::Centre, false);
    return;
  }
  static constexpr int16_t WORD_X[] = {120, 242, 366};
  static constexpr int16_t WORD_Y[] = {590, 600, 594};
  for (int i = 0; i < count; ++i) {
    page.text(Face::Italic, WORD_X[i], WORD_Y[i], data.day->words[i], Align::Centre, false, 114);
  }
}

// Seven moons, waxing across the week.
void moons(const Page& page, const uint16_t streak) {
  char line[48];
  countText(line, sizeof(line), streak, StrId::STR_MOONS_NONE, StrId::STR_MOONS_ONE, StrId::STR_MOONS_FORMAT);
  page.text(Face::Bold, MIDDLE, 640, line, Align::Centre);
  const int filled = ReceiptDay::loyaltyCard(streak).filled;
  for (int i = 0; i < 7; ++i) {
    const int cx = MIDDLE - 114 + i * 38;
    constexpr int CY = 667;
    if (i < filled) {
      page.disc(cx, CY, 13);
      const int offset = 8 + i * 5;
      if (offset < 27) page.disc(cx + offset, CY - 2, 13, false);
    }
    page.ring(cx, CY, 13);
  }
}
}  // namespace

void drawMoonTab(const Page& page, const ReadingReceiptData& data) {
  sky(page);
  page.paper(48, 384, 150, 732, false);
  page.artAt(receipt_art::cat, 150, 122, false);
  page.art(receipt_art::moonSnore, false);

  page.art(receipt_art::moonTitle);
  page.text(Face::Italic, MIDDLE, 221, tr(STR_MOON_CHARGED), Align::Centre);
  char date[32];
  dateLabel(date, sizeof(date), data.date);
  page.text(Face::Italic, MIDDLE, 245, date, Align::Centre);
  page.dashes(LEFT, RIGHT, 258, 2, 5);
  books(page, data);
  page.dashes(LEFT, RIGHT, 390, 2, 5);
  total(page, data);
  constellation(page, data);
  moons(page, data.streak);
  page.text(Face::Script, MIDDLE, 714, tr(STR_MOON_LIGHTS), Align::Centre);
  page.text(Face::Italic, MIDDLE, 773, tr(STR_MOON_DREAMS), Align::Centre, false);
}
}  // namespace receipt
