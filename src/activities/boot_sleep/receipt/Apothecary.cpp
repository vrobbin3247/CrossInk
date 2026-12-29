#include <cstdio>

#include "ReceiptAssets.h"
#include "ReceiptPage.h"

// Dr. Marginalia's Apothecary of Tales: the day's reading as a dispensed prescription.
namespace receipt {
namespace {
constexpr int LEFT = 48;
constexpr int RIGHT = 432;

void label(const Page& page, const ReadingReceiptData& data) {
  page.fill(LEFT, 224, RIGHT - LEFT, 34);
  char date[32];
  dateLabel(date, sizeof(date), data.date);
  char line[64];
  snprintf(line, sizeof(line), tr(STR_APO_DISPENSED_FORMAT), date);
  page.text(Face::Bold, LEFT + 12, 248, line, Align::Left, false, 250);
  snprintf(line, sizeof(line), tr(STR_APO_NUMBER_FORMAT), static_cast<unsigned>(data.visits));
  page.text(Face::Bold, RIGHT - 12, 248, line, Align::Right, false, 100);
  page.text(Face::Script, LEFT, 300, "Rx");
  page.text(Face::Italic, LEFT + 58, 298, tr(STR_APO_DIRECTIONS), Align::Left, true, RIGHT - LEFT - 58);
}

void books(const Page& page, const ReadingReceiptData& data) {
  const Books today = booksOf(data);
  if (today.count == 0) {
    page.text(Face::Bold, MIDDLE, 374, tr(STR_APO_NOTHING), Align::Centre);
    page.text(Face::Italic, MIDDLE, 402, tr(STR_APO_SEALED), Align::Centre);
    return;
  }
  for (size_t i = 0; i < today.count; ++i) {
    const auto& book = *today.top[i];
    const int y = 342 + static_cast<int>(i) * 60 + (today.count == 1 ? 30 : 0);
    page.text(Face::Bold, LEFT, y, book.title, Align::Left, true, RIGHT - LEFT);
    char detail[64];
    countText(detail, sizeof(detail), book.pages, StrId::STR_APO_NO_PAGE, StrId::STR_APO_PAGE_ONE,
              StrId::STR_APO_PAGES_FORMAT);
    char minutes[24];
    minutesText(minutes, sizeof(minutes), book.seconds);
    page.leader(LEFT + 16, RIGHT, y + 26, Face::Italic, detail, Face::Bold, minutes);
  }
}

void sideEffects(const Page& page, const ReadingReceiptData& data) {
  page.text(Face::Bold, MIDDLE, 546, tr(STR_APO_EFFECTS), Align::Centre);
  const int count = wordCountOf(data);
  if (count == 0) {
    page.text(Face::Italic, MIDDLE, 596, tr(STR_APO_NO_EFFECTS), Align::Centre);
    return;
  }
  page.text(Face::Italic, MIDDLE, 568, tr(STR_APO_SUDDEN), Align::Centre);
  wordGrid(page, data, Face::Italic, MIDDLE, 592 + (3 - wordRows(count)) * 11, 23, 128);
}

void doses(const Page& page, const uint16_t streak) {
  char line[64];
  countText(line, sizeof(line), streak, StrId::STR_APO_TAKEN_NONE, StrId::STR_APO_TAKEN_ONE,
            StrId::STR_APO_TAKEN_FORMAT);
  page.text(Face::Bold, MIDDLE, 670, line, Align::Centre);
  const int filled = ReceiptDay::loyaltyCard(streak).filled;
  for (int i = 0; i < 7; ++i) {
    const int cx = MIDDLE - 138 + i * 46;
    if (i < filled) {
      page.artAt(receipt_art::bottle, cx, 701);
    } else {
      page.roundFrame(cx - 12, 690, 24, 33, 6, 2);
      page.roundFrame(cx - 5, 680, 10, 11, 1, 2);
    }
  }
}
}  // namespace

void drawApothecary(const Page& page, const ReadingReceiptData& data) {
  page.screen(false);
  page.frame(10, 10, 461, 781, 4);
  page.frame(20, 20, 441, 761, 1);
  for (const int cx : {20, PAGE_WIDTH - 20}) {
    for (const int cy : {20, PAGE_HEIGHT - 20}) {
      page.disc(cx, cy, 13, false);
      page.ring(cx, cy, 13);
      page.artAt(receipt_art::spark18, cx, cy);
    }
  }

  page.art(receipt_art::apothecaryHeader);
  page.text(Face::Italic, MIDDLE, 213, tr(STR_APO_TAGLINE), Align::Centre);
  label(page, data);
  books(page, data);
  page.fill(LEFT, 443, RIGHT - LEFT, 3);

  page.text(Face::Script, LEFT, 496, tr(STR_APO_DOSE), Align::Left, true, 150);
  char minutes[24];
  minutesText(minutes, sizeof(minutes), data.totalSeconds);
  page.text(Face::Numeral, RIGHT, 506, minutes, Align::Right, true, 220);
  page.fill(LEFT, 521, RIGHT - LEFT, 1);

  sideEffects(page, data);
  page.dashes(LEFT, RIGHT, 646, 3, 4);
  doses(page, data.streak);
  page.text(Face::Script, MIDDLE, 747, tr(STR_APO_REPEAT), Align::Centre);
  page.text(Face::Italic, MIDDLE, 769, tr(STR_APO_WARNING), Align::Centre);
}
}  // namespace receipt
