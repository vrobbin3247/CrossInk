#include <cstdio>

#include "ReceiptAssets.h"
#include "ReceiptPage.h"

// Night Owl Café: a till receipt clipped up on a night sky, with a loyalty card.
namespace receipt {
namespace {
constexpr int LEFT = 62;
constexpr int RIGHT = 418;

void header(const Page& page, const ReadingStatsDate& date) {
  page.art(receipt_art::clipHalo, false);
  page.art(receipt_art::clip);
  page.art(receipt_art::nightOwlHeader);
  page.text(Face::Italic, MIDDLE, 194, tr(STR_CAFE_TAGLINE), Align::Centre);
  page.fill(LEFT, 208, RIGHT - LEFT, 3);
  page.fill(LEFT, 214, RIGHT - LEFT, 1);

  // Each day of the week has its own blend; the date itself is on the right.
  static constexpr StrId BLENDS[] = {StrId::STR_CAFE_BLEND_MON, StrId::STR_CAFE_BLEND_TUE, StrId::STR_CAFE_BLEND_WED,
                                     StrId::STR_CAFE_BLEND_THU, StrId::STR_CAFE_BLEND_FRI, StrId::STR_CAFE_BLEND_SAT,
                                     StrId::STR_CAFE_BLEND_SUN};  // Monday first.
  page.text(Face::Italic, LEFT, 236, I18N.get(BLENDS[readingStatsDayOfWeekIndex(date) % 7]), Align::Left, true, 230);
  char shortDate[24];
  formatReadingStatsShortDate(date, shortDate, sizeof(shortDate));
  page.text(Face::Italic, RIGHT, 236, shortDate, Align::Right, true, 120);
}

void books(const Page& page, const ReadingReceiptData& data) {
  const Books today = booksOf(data);
  if (today.count == 0) {
    page.text(Face::Bold, MIDDLE, 290, tr(STR_CAFE_NOTHING_ORDERED), Align::Centre);
    page.text(Face::Italic, MIDDLE, 318, tr(STR_CAFE_KETTLE), Align::Centre);
    return;
  }
  for (size_t i = 0; i < today.count; ++i) {
    const auto& book = *today.top[i];
    // A single book sits in the middle of the space for two.
    const int y = 268 + static_cast<int>(i) * 56 + (today.count == 1 ? 28 : 0);
    page.text(Face::Bold, LEFT, y, book.title, Align::Left, true, RIGHT - LEFT);
    const char* size = i == 0 ? tr(STR_CAFE_TALL_POUR) : tr(STR_CAFE_SHORT_SHOT);
    char detail[64];
    if (book.pages == 1) {
      snprintf(detail, sizeof(detail), tr(STR_CAFE_POUR_ONE_FORMAT), size);
    } else {
      snprintf(detail, sizeof(detail), tr(STR_CAFE_POUR_FORMAT), size, static_cast<unsigned>(book.pages));
    }
    char minutes[24];
    minutesText(minutes, sizeof(minutes), book.seconds);
    page.leader(LEFT, RIGHT, y + 24, Face::Italic, detail, Face::Bold, minutes);
  }
}

void words(const Page& page, const ReadingReceiptData& data) {
  page.dashes(LEFT, RIGHT, 366, 2, 5);
  page.text(Face::Bold, LEFT, 392, tr(STR_CAFE_SPRINKLES));
  const int count = wordCountOf(data);
  if (count == 0) {
    page.text(Face::Italic, MIDDLE, 442, tr(STR_CAFE_NO_WORDS), Align::Centre);
    return;
  }
  // Fewer than three rows sit in the middle of the space for three.
  wordGrid(page, data, Face::Italic, MIDDLE, 418 + (3 - wordRows(count)) * 12, 24, 119);
}

void total(const Page& page, const uint32_t seconds) {
  page.fill(LEFT, 480, RIGHT - LEFT, 1);
  page.fill(LEFT, 490, RIGHT - LEFT, 58);
  page.text(Face::Script, LEFT + 16, 527, tr(STR_CAFE_BREWED), Align::Left, false, 170);
  char minutes[24];
  minutesText(minutes, sizeof(minutes), seconds);
  page.text(Face::Big, RIGHT - 16, 533, minutes, Align::Right, false, 170);
}

void loyaltyCard(const Page& page, const uint16_t streak) {
  const auto card = ReceiptDay::loyaltyCard(streak);
  char line[96];
  snprintf(line, sizeof(line), tr(STR_CAFE_CARD_FORMAT), static_cast<unsigned>(card.number));
  page.text(Face::Bold, MIDDLE, 576, line, Align::Centre);

  const receipt_art::Art* beans[3] = {&receipt_art::bean0, &receipt_art::bean1, &receipt_art::bean2};
  const bool full = card.filled == 7;
  for (int i = 0; i < 7; ++i) {
    const int cx = LEFT + 22 + i * 52;
    constexpr int CY = 610;
    const bool onTheHouse = full && i == 6;  // The seventh bean fills its circle.
    if (onTheHouse) {
      page.disc(cx, CY, 21);
    } else {
      page.ring(cx, CY, 21);
    }
    if (i < card.filled) {
      page.artAt(*beans[i % 3], cx, CY, !onTheHouse);
    } else if (i == 6) {
      page.text(Face::Bold, cx, CY + 7, "?", Align::Centre);
    }
  }

  const unsigned nights = streak;
  if (streak == 0) {
    snprintf(line, sizeof(line), "%s", tr(STR_CAFE_CARD_EMPTY));
  } else if (streak == 1) {
    snprintf(line, sizeof(line), "%s", tr(STR_CAFE_CARD_FIRST));
  } else if (full) {
    snprintf(line, sizeof(line), tr(STR_CAFE_CARD_FULL_FORMAT), nights);
  } else if (card.number == 1) {
    snprintf(line, sizeof(line), tr(STR_CAFE_CARD_SEVENTH_FORMAT), nights);
  } else {
    snprintf(line, sizeof(line), tr(STR_CAFE_CARD_MORE_FORMAT), nights, 7u - card.filled);
  }
  page.text(Face::Italic, MIDDLE, 658, line, Align::Centre);
}
}  // namespace

void drawNightOwl(const Page& page, const ReadingReceiptData& data) {
  page.screen(true);
  page.dots(9, false);
  page.paper(36, 408, 46, 772, false);
  header(page, data.date);
  books(page, data);
  words(page, data);
  total(page, data.totalSeconds);
  loyaltyCard(page, data.streak);
  page.wave(LEFT, RIGHT, 682);
  page.text(Face::Script, MIDDLE, 722, tr(STR_CAFE_TIP), Align::Centre);
  page.text(Face::Italic, MIDDLE, 750, tr(STR_CAFE_REFILLS), Align::Centre);
}
}  // namespace receipt
