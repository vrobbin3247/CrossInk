#include <cstdio>

#include "ReceiptAssets.h"
#include "ReceiptPage.h"

// The Corner Bookshop: an itemised bill, stamped paid, with a sleeping shop cat.
namespace receipt {
namespace {
constexpr int LEFT = 56;
constexpr int RIGHT = 424;

void books(const Page& page, const ReadingReceiptData& data) {
  const Books today = booksOf(data);
  if (today.count == 0) {
    page.text(Face::Bold, MIDDLE, 262, tr(STR_SHOP_NOTHING), Align::Centre);
    page.text(Face::Italic, MIDDLE, 290, tr(STR_SHOP_OPEN), Align::Centre);
    return;
  }
  for (size_t i = 0; i < today.count; ++i) {
    const auto& book = *today.top[i];
    const int y = 230 + static_cast<int>(i) * 62 + (today.count == 1 ? 31 : 0);
    page.text(Face::Bold, LEFT, y, "1 x");
    page.text(Face::Bold, LEFT + 40, y, book.title, Align::Left, true, RIGHT - LEFT - 40);
    char detail[64];
    countText(detail, sizeof(detail), book.pages, StrId::STR_SHOP_NO_PAGE, StrId::STR_SHOP_PAGE_ONE,
              StrId::STR_SHOP_PAGES_FORMAT);
    char minutes[24];
    minutesText(minutes, sizeof(minutes), book.seconds);
    page.leader(LEFT + 40, RIGHT, y + 26, Face::Italic, detail, Face::Bold, minutes);
  }
}

void total(const Page& page, const ReadingReceiptData& data) {
  page.text(Face::Bold, LEFT, 394, tr(STR_SHOP_TOTAL), Align::Left, true, 200);
  char number[16];
  snprintf(number, sizeof(number), "%lu", minutesFor(data.totalSeconds));
  page.text(Face::Numeral, RIGHT, 400, number, Align::Right);
  page.text(Face::Italic, RIGHT, 426, tr(STR_SHOP_ELSEWHERE), Align::Right, true, 190);
  char pages[48];
  countText(pages, sizeof(pages), pagesOf(data), StrId::STR_SHOP_NO_ALL_PAGES, StrId::STR_SHOP_ALL_PAGE_ONE,
            StrId::STR_SHOP_ALL_PAGES_FORMAT);
  page.text(Face::Italic, LEFT, 426, pages, Align::Left, true, 170);
}

void words(const Page& page, const ReadingReceiptData& data) {
  const int count = wordCountOf(data);
  char heading[64];
  countText(heading, sizeof(heading), static_cast<unsigned>(count), StrId::STR_SHOP_NO_WORDS, StrId::STR_SHOP_WORD_ONE,
            StrId::STR_SHOP_WORDS_FORMAT);
  page.text(Face::Bold, LEFT, 476, heading, Align::Left, true, RIGHT - LEFT);
  if (count > 3) {
    wordGrid(page, data, Face::Italic, MIDDLE, 506 + (3 - wordRows(count)) * 12, 24, 122);
    return;
  }
  // Up to three are itemised like purchases.
  for (int i = 0; i < count; ++i) {
    const int y = 506 + i * 26;
    page.artAt(receipt_art::spark12, LEFT + 8, y - 6);
    page.leader(LEFT + 24, RIGHT, y, Face::Script, data.day->words[i], Face::Italic, tr(STR_SHOP_NO_CHARGE));
  }
}

void stampAndCat(const Page& page, const ReadingReceiptData& data) {
  char days[48];
  countText(days, sizeof(days), data.streak, StrId::STR_RCPT_DAY_NONE, StrId::STR_RCPT_DAY_ONE,
            StrId::STR_RCPT_DAYS_FORMAT);
  const StampLine lines[] = {{booksOf(data).count ? tr(STR_SHOP_PAID) : tr(STR_SHOP_UNPAID), -2}, {days, 24}};
  page.stamp(154, 632, 9, 196, 76, lines, 2);
  page.artAt(receipt_art::cat, 346, 648);
  page.art(receipt_art::bookshopSnore);
}
}  // namespace

void drawBookshop(const Page& page, const ReadingReceiptData& data) {
  page.screen(false);
  page.dots(6, true);
  page.paper(42, 408, 30, 778, true);  // Shadow.
  page.paper(36, 408, 24, 772, false);
  page.paperEdge(36, 408, 24, 772);

  page.art(receipt_art::bookshopHeader);
  page.text(Face::Italic, MIDDLE, 158, tr(STR_SHOP_TAGLINE), Align::Centre);
  char date[32];
  dateLabel(date, sizeof(date), data.date);
  page.text(Face::Italic, MIDDLE, 183, date, Align::Centre);
  page.wave(LEFT, RIGHT, 198);
  books(page, data);
  page.wave(LEFT, RIGHT, 342);
  total(page, data);
  page.dashes(LEFT, RIGHT, 446, 6, 5);
  words(page, data);
  page.dashes(LEFT, RIGHT, 570, 6, 5);
  stampAndCat(page, data);
  page.text(Face::Script, MIDDLE, 704, tr(STR_SHOP_REFUNDS), Align::Centre);
  page.barcode(MIDDLE - 118, MIDDLE + 118, 716, 33, 7);
  page.text(Face::Italic, MIDDLE, 766, tr(STR_SHOP_COME_BACK), Align::Centre);
}
}  // namespace receipt
