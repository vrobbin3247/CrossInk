#include <cstdio>

#include "ReceiptAssets.h"
#include "ReceiptPage.h"

// The Night Express: a ticket from today to elsewhere, with a tear-off stub.
namespace receipt {
namespace {
constexpr int LEFT = 40;
constexpr int RIGHT = 440;

void route(const Page& page) {
  page.text(Face::Italic, LEFT, 264, tr(STR_TRAIN_FROM));
  page.text(Face::Italic, RIGHT, 264, tr(STR_TRAIN_TO), Align::Right);
  page.text(Face::Script, LEFT, 298, tr(STR_TRAIN_TODAY), Align::Left, true, 100);
  page.text(Face::Script, RIGHT, 298, tr(STR_TRAIN_ELSEWHERE), Align::Right, true, 150);
  page.dashes(150, 262, 290, 4, 5);
  const int xs[] = {262, 280, 262};
  const int ys[] = {282, 291, 300};
  page.polygon(xs, ys, 3, true);
}

void stops(const Page& page, const ReadingReceiptData& data) {
  const Books today = booksOf(data);
  if (today.count == 0) {
    page.text(Face::Bold, MIDDLE, 360, tr(STR_TRAIN_NOTHING), Align::Centre);
    page.text(Face::Italic, MIDDLE, 390, tr(STR_TRAIN_IDLE), Align::Centre);
    return;
  }
  for (size_t i = 0; i < today.count; ++i) {
    const auto& book = *today.top[i];
    const int y = 340 + static_cast<int>(i) * 58 + (today.count == 1 ? 29 : 0);
    page.ring(LEFT + 10, y - 7, 10, 3);
    if (i + 1 < today.count) page.fill(LEFT + 9, y + 3, 3, 40);
    page.text(Face::Bold, LEFT + 34, y, book.title, Align::Left, true, RIGHT - LEFT - 34);
    char detail[80];
    if (book.pages == 1) {
      snprintf(detail, sizeof(detail), tr(STR_TRAIN_LEG_ONE_FORMAT), minutesFor(book.seconds));
    } else {
      snprintf(detail, sizeof(detail), tr(STR_TRAIN_LEG_FORMAT), minutesFor(book.seconds),
               static_cast<unsigned>(book.pages));
    }
    page.text(Face::Italic, LEFT + 34, y + 23, detail, Align::Left, true, RIGHT - LEFT - 34);
  }
}

void tallies(const Page& page, const ReadingReceiptData& data) {
  const unsigned long values[] = {minutesFor(data.totalSeconds), pagesOf(data),
                                  static_cast<unsigned long>(wordCountOf(data))};
  const char* labels[] = {tr(STR_TRAIN_MINUTES), tr(STR_TRAIN_PAGES), tr(STR_TRAIN_WORDS)};
  for (int i = 0; i < 3; ++i) {
    const int cx = LEFT + 66 + i * 134;
    page.roundFrame(cx - 60, 430, 120, 66, 10, 2);
    char number[16];
    snprintf(number, sizeof(number), "%lu", values[i]);
    page.text(Face::Big, cx, 471, number, Align::Centre);
    page.text(Face::Italic, cx, 490, labels[i], Align::Centre, true, 110);
  }
  const int count = wordCountOf(data);
  if (count == 0) return;
  page.text(Face::Italic, MIDDLE, 517, tr(STR_TRAIN_PICKED), Align::Centre);
  wordGrid(page, data, Face::Italic, MIDDLE, 538 + (3 - wordRows(count)) * 10, 20, 133);
}

void stub(const Page& page, const uint16_t streak, const bool boarded) {
  page.dashes(36, PAGE_WIDTH - 36, 589, 8, 7);
  page.text(Face::Bold, LEFT, 634, tr(STR_TRAIN_KEEP), Align::Left, true, 200);
  if (streak == 0) {
    page.text(Face::Italic, LEFT, 668, tr(STR_TRAIN_WAITING), Align::Left, true, 220);
  } else {
    char line[64];
    snprintf(line, sizeof(line), tr(STR_TRAIN_SEAT_FORMAT), static_cast<unsigned>(streak));
    page.text(Face::Stamp, LEFT, 662, line, Align::Left, true, 200);
    if (streak == 1) {
      snprintf(line, sizeof(line), "%s", tr(STR_TRAIN_NIGHT_ONE));
    } else {
      snprintf(line, sizeof(line), tr(STR_TRAIN_NIGHTS_FORMAT), static_cast<unsigned>(streak));
    }
    page.text(Face::Italic, LEFT, 686, line, Align::Left, true, 220);
    page.text(Face::Italic, LEFT, 706, tr(STR_TRAIN_MISSING), Align::Left, true, 220);
  }
  if (!boarded) return;  // The ticket is punched once something was read.
  const StampLine lines[] = {{tr(STR_TRAIN_PUNCHED), -1}, {tr(STR_TRAIN_ABOARD), 24}};
  page.stamp(352, 658, -11, 150, 68, lines, 2);
}
}  // namespace

void drawNightTrain(const Page& page, const ReadingReceiptData& data) {
  page.screen(true);
  page.roundFill(16, 16, PAGE_WIDTH - 32, PAGE_HEIGHT - 32, 18, false);
  page.disc(16, 590, 16);
  page.disc(PAGE_WIDTH - 16, 590, 16);
  page.fill(28, 28, PAGE_WIDTH - 56, 163);
  page.art(receipt_art::trainWindow, false);

  page.text(Face::Script, LEFT, 222, tr(STR_TRAIN_ADMIT), Align::Left, true, 270);
  char date[32];
  dateLabel(date, sizeof(date), data.date);
  page.text(Face::Bold, RIGHT, 222, date, Align::Right, true, 130);
  page.fill(LEFT, 235, RIGHT - LEFT, 3);

  route(page);
  stops(page, data);
  tallies(page, data);
  stub(page, data.streak, booksOf(data).count > 0);
  page.barcode(LEFT, RIGHT, 718, 36, 21);
  page.text(Face::Italic, MIDDLE, 774, tr(STR_TRAIN_NEXT), Align::Centre);
}
}  // namespace receipt
