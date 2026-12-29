#include "NightOwlReceipt.h"

#include <EpdFont.h>
#include <EpdFontFamily.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Utf8.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "NightOwlAssets.h"
#include "fontIds.h"

namespace {
// Registered only while the receipt is being drawn.
enum Face : uint8_t { Bold, Italic, Script, Big, FaceCount };
constexpr int FACE_IDS[FaceCount] = {0x4E4F0001, 0x4E4F0002, 0x4E4F0003, 0x4E4F0004};
const EpdFont faces[FaceCount] = {EpdFont(&night_owl::nightOwlBoldData), EpdFont(&night_owl::nightOwlItalicData),
                                  EpdFont(&night_owl::nightOwlScriptData), EpdFont(&night_owl::nightOwlBigData)};

// The design is one 480 x 800 page, centred on larger screens.
constexpr int PAGE_WIDTH = 480;
constexpr int PAGE_HEIGHT = 800;
constexpr int PAPER_LEFT = 36;
constexpr int PAPER_WIDTH = 408;  // A whole number of 24 px teeth.
constexpr int PAPER_TOP = 46;
constexpr int PAPER_BOTTOM = 772;
constexpr int LEFT = 62;
constexpr int RIGHT = 418;
constexpr int MIDDLE = PAGE_WIDTH / 2;

enum class Align : uint8_t { Left, Centre, Right };

// Any reading at all shows as at least a minute, so the total never reads 0 beside a book's 1.
unsigned long minutesFor(const uint32_t seconds) { return seconds == 0 ? 0 : std::max<uint32_t>(1, seconds / 60); }

class Page {
 public:
  explicit Page(GfxRenderer& renderer)
      : renderer(renderer),
        originX((renderer.getScreenWidth() - PAGE_WIDTH) / 2),
        originY((renderer.getScreenHeight() - PAGE_HEIGHT) / 2) {}

  // `baseline` is where the letters sit. Text the café faces cannot show uses the UI font.
  void text(const Face face, const int x, const int baseline, const char* value, const Align align = Align::Left,
            const bool black = true, const int maxWidth = RIGHT - LEFT) const {
    int fontId = FACE_IDS[face];
    auto style = EpdFontFamily::REGULAR;
    const auto* bytes = reinterpret_cast<const unsigned char*>(value);
    while (const uint32_t cp = utf8NextCodepoint(&bytes)) {
      if (!faces[face].hasCodepoint(cp)) {
        fontId = UI_12_FONT_ID;
        if (face != Italic) style = EpdFontFamily::BOLD;
        break;
      }
    }
    const std::string fitted = renderer.truncatedText(fontId, value, maxWidth, style);
    const int width = renderer.getTextWidth(fontId, fitted.c_str(), style);
    const int left = align == Align::Left ? x : align == Align::Right ? x - width : x - width / 2;
    renderer.drawText(fontId, originX + left, originY + baseline - renderer.getFontAscenderSize(fontId), fitted.c_str(),
                      black, style);
  }

  int width(const Face face, const char* value) const { return renderer.getTextWidth(FACE_IDS[face], value); }

  void art(const night_owl::Art& picture, const int x, const int y, const bool black = true) const {
    for (int row = 0; row < picture.height; ++row) {
      for (int column = 0; column < picture.width; ++column) {
        const int bit = row * picture.width + column;
        if (picture.bits[bit / 8] & (0x80 >> (bit % 8))) {
          renderer.drawPixel(originX + x + column, originY + y + row, black);
        }
      }
    }
  }

  void fill(const int x, const int y, const int w, const int h, const bool black = true) const {
    renderer.fillRect(originX + x, originY + y, w, h, black);
  }

  void line(const int x0, const int y0, const int x1, const int y1, const int width = 1) const {
    renderer.drawLine(originX + x0, originY + y0, originX + x1, originY + y1, width, true);
  }

  // A round punch on the loyalty card.
  void circle(const int cx, const int cy, const int radius, const bool filled) const {
    const int x = originX + cx - radius;
    const int y = originY + cy - radius;
    if (filled) {
      renderer.fillRoundedRect(x, y, radius * 2, radius * 2, radius, Color::Black);
    } else {
      renderer.drawRoundedRect(x, y, radius * 2, radius * 2, 2, radius, true);
    }
  }

  // Night sky with a torn-off strip of till paper on it.
  void paper() const {
    const int screenWidth = renderer.getScreenWidth();
    const int screenHeight = renderer.getScreenHeight();
    renderer.fillRect(0, 0, screenWidth, screenHeight, true);
    for (int row = 0, y = 0; y < screenHeight; ++row, y += 9) {
      for (int x = (row % 2) * 4; x < screenWidth; x += 9) renderer.drawPixel(x, y, false);
    }
    fill(PAPER_LEFT, PAPER_TOP, PAPER_WIDTH, PAPER_BOTTOM - PAPER_TOP, false);
    for (int x = PAPER_LEFT; x < PAPER_LEFT + PAPER_WIDTH; x += 24) {
      const int xs[3] = {originX + x, originX + x + 12, originX + x + 24};
      const int top[3] = {originY + PAPER_TOP, originY + PAPER_TOP - 6, originY + PAPER_TOP};
      const int bottom[3] = {originY + PAPER_BOTTOM - 1, originY + PAPER_BOTTOM + 6, originY + PAPER_BOTTOM - 1};
      renderer.fillPolygon(xs, top, 3, false);
      renderer.fillPolygon(xs, bottom, 3, false);
    }
  }

 private:
  GfxRenderer& renderer;
  const int originX;
  const int originY;
};

void drawHeader(const Page& page, const ReadingStatsDate& date) {
  page.art(night_owl::clipHaloArt, MIDDLE - 78, 3, false);
  page.art(night_owl::clipArt, MIDDLE - 78, 3);
  page.art(night_owl::headerArt, 60, 70);
  page.text(Italic, MIDDLE, 194, tr(STR_CAFE_TAGLINE), Align::Centre);
  page.fill(LEFT, 208, RIGHT - LEFT, 3);
  page.fill(LEFT, 214, RIGHT - LEFT, 1);

  char order[48];
  snprintf(order, sizeof(order), tr(STR_CAFE_ORDER_FORMAT), static_cast<unsigned>(date.day),
           static_cast<unsigned>(date.month));
  page.text(Italic, LEFT, 236, order, Align::Left, true, 230);
  char shortDate[24];
  formatReadingStatsShortDate(date, shortDate, sizeof(shortDate));
  page.text(Italic, RIGHT, 236, shortDate, Align::Right, true, 120);
}

void drawBooks(const Page& page, const ReceiptDay::Day* day) {
  const ReceiptDay::Book* top[ReceiptDay::SHOWN_BOOKS]{};
  const size_t count = day ? ReceiptDay::topBooks(*day, top) : 0;
  if (count == 0) {
    page.text(Bold, MIDDLE, 290, tr(STR_CAFE_NOTHING_ORDERED), Align::Centre);
    page.text(Italic, MIDDLE, 318, tr(STR_CAFE_KETTLE), Align::Centre);
    return;
  }
  for (size_t i = 0; i < count; ++i) {
    // A single book sits in the middle of the space for two.
    const int y = 268 + static_cast<int>(i) * 56 + (count == 1 ? 28 : 0);
    page.text(Bold, LEFT, y, top[i]->title);

    const char* size = i == 0 ? tr(STR_CAFE_TALL_POUR) : tr(STR_CAFE_SHORT_SHOT);
    char detail[64];
    if (top[i]->pages == 1) {
      snprintf(detail, sizeof(detail), tr(STR_CAFE_POUR_ONE_FORMAT), size);
    } else {
      snprintf(detail, sizeof(detail), tr(STR_CAFE_POUR_FORMAT), size, static_cast<unsigned>(top[i]->pages));
    }
    char minutes[24];
    snprintf(minutes, sizeof(minutes), tr(STR_CAFE_MINUTES_FORMAT), minutesFor(top[i]->seconds));
    page.text(Italic, LEFT, y + 24, detail, Align::Left, true, 250);
    page.text(Bold, RIGHT, y + 24, minutes, Align::Right, true, 90);
    // Leader dots between the two.
    for (int x = LEFT + page.width(Italic, detail) + 8; x < RIGHT - page.width(Bold, minutes) - 8; x += 8) {
      page.fill(x, y + 21, 2, 2);
    }
  }
}

void drawWords(const Page& page, const ReceiptDay::Day* day) {
  for (int x = LEFT; x < RIGHT; x += 7) page.fill(x, 366, 2, 2);
  page.text(Bold, LEFT, 392, tr(STR_CAFE_SPRINKLES));

  const int count = day ? static_cast<int>(ReceiptDay::wordCount(*day)) : 0;
  if (count == 0) {
    page.text(Italic, MIDDLE, 442, tr(STR_CAFE_NO_WORDS), Align::Centre);
    return;
  }
  // Three to a row; fewer rows sit in the middle of the space for three.
  constexpr int COLUMN = 119;
  const int rows = (count + 2) / 3;
  for (int i = 0; i < count; ++i) {
    const int row = i / 3;
    const int inRow = std::min(3, count - row * 3);
    const int x = MIDDLE + (i % 3) * COLUMN - (inRow - 1) * COLUMN / 2;
    page.text(Italic, x, 418 + (3 - rows) * 12 + row * 24, day->words[i], Align::Centre, true, COLUMN - 8);
  }
}

void drawTotal(const Page& page, const uint32_t totalSeconds) {
  page.fill(LEFT, 480, RIGHT - LEFT, 1);
  page.fill(LEFT, 490, RIGHT - LEFT, 58);
  page.text(Script, LEFT + 16, 527, tr(STR_CAFE_BREWED), Align::Left, false, 170);
  char minutes[24];
  snprintf(minutes, sizeof(minutes), tr(STR_CAFE_MINUTES_FORMAT), minutesFor(totalSeconds));
  page.text(Big, RIGHT - 16, 533, minutes, Align::Right, false, 170);
}

void drawLoyaltyCard(const Page& page, const uint16_t streak) {
  const auto card = ReceiptDay::loyaltyCard(streak);
  char line[96];
  snprintf(line, sizeof(line), tr(STR_CAFE_CARD_FORMAT), static_cast<unsigned>(card.number));
  page.text(Bold, MIDDLE, 576, line, Align::Centre);

  const night_owl::Art* beans[3] = {&night_owl::beanArt0, &night_owl::beanArt1, &night_owl::beanArt2};
  const bool full = card.filled == 7;
  for (int i = 0; i < 7; ++i) {
    const int cx = LEFT + 22 + i * 52;
    constexpr int CY = 610;
    const bool onTheHouse = full && i == 6;  // The seventh bean fills its circle.
    page.circle(cx, CY, 21, onTheHouse);
    if (i < card.filled) {
      const auto& bean = *beans[i % 3];
      page.art(bean, cx - bean.width / 2, CY - bean.height / 2, !onTheHouse);
    } else if (i == 6) {
      page.text(Bold, cx, CY + 7, "?", Align::Centre);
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
  page.text(Italic, MIDDLE, 658, line, Align::Centre);
}

void drawFooter(const Page& page) {
  int lastY = 682;
  for (int x = LEFT + 2; x <= RIGHT; x += 2) {
    const int y = 682 + static_cast<int>(lroundf(3.0f * sinf((x - LEFT) * 6.2831853f / 16.0f)));
    page.line(x - 2, lastY, x, y, 2);
    lastY = y;
  }
  page.text(Script, MIDDLE, 722, tr(STR_CAFE_TIP), Align::Centre);
  page.text(Italic, MIDDLE, 750, tr(STR_CAFE_REFILLS), Align::Centre);
}
}  // namespace

void drawNightOwlReceipt(GfxRenderer& renderer, const NightOwlReceiptData& data) {
  for (int i = 0; i < FaceCount; ++i) renderer.insertFont(FACE_IDS[i], EpdFontFamily(&faces[i]));
  const Page page(renderer);
  page.paper();
  drawHeader(page, data.date);
  drawBooks(page, data.day);
  drawWords(page, data.day);
  drawTotal(page, data.totalSeconds);
  drawLoyaltyCard(page, data.streak);
  drawFooter(page);
  for (const int id : FACE_IDS) renderer.removeFont(id);
}
