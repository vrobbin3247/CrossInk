#include "ReceiptPage.h"

#include <EpdFont.h>
#include <EpdFontFamily.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "ReceiptAssets.h"
#include "fontIds.h"

namespace receipt {
namespace {
// Registered only while a receipt is being drawn.
constexpr int FACE_COUNT = 6;
constexpr int FACE_IDS[FACE_COUNT] = {0x52430001, 0x52430002, 0x52430003, 0x52430004, 0x52430005, 0x52430006};
const EpdFont FACES[FACE_COUNT] = {EpdFont(&receipt_art::boldFont),    EpdFont(&receipt_art::italicFont),
                                   EpdFont(&receipt_art::scriptFont),  EpdFont(&receipt_art::bigFont),
                                   EpdFont(&receipt_art::numeralFont), EpdFont(&receipt_art::stampFont)};

bool covers(const EpdFont& font, const char* value) {
  const auto* bytes = reinterpret_cast<const unsigned char*>(value);
  while (const uint32_t cp = utf8NextCodepoint(&bytes)) {
    if (!font.hasCodepoint(cp)) return false;
  }
  return true;
}

bool artBit(const uint8_t* bits, const int index) { return bits[index / 8] & (0x80 >> (index % 8)); }

uint32_t nextRandom(uint32_t& state) {
  state = state * 1664525u + 1013904223u;
  return state >> 8;
}

bool insideRounded(const int x, const int y, const int left, const int top, const int right, const int bottom,
                   const int radius) {
  if (x < left || x > right || y < top || y > bottom) return false;
  const int dx = std::max({left + radius - x, x - (right - radius), 0});
  const int dy = std::max({top + radius - y, y - (bottom - radius), 0});
  return dx * dx + dy * dy <= radius * radius;
}
}  // namespace

Page::Page(GfxRenderer& renderer)
    : renderer(renderer),
      originX((renderer.getScreenWidth() - PAGE_WIDTH) / 2),
      originY((renderer.getScreenHeight() - PAGE_HEIGHT) / 2) {
  for (int i = 0; i < FACE_COUNT; ++i) renderer.insertFont(FACE_IDS[i], EpdFontFamily(&FACES[i]));
}

Page::~Page() {
  for (const int id : FACE_IDS) renderer.removeFont(id);
}

int Page::fontFor(Face& face, const char* value, int& style) const {
  style = EpdFontFamily::REGULAR;
  const int index = static_cast<int>(face);
  if (covers(FACES[index], value)) return FACE_IDS[index];
  if (face != Face::Italic) style = EpdFontFamily::BOLD;
  return UI_12_FONT_ID;
}

int Page::width(Face face, const char* value) const {
  int style = 0;
  const int id = fontFor(face, value, style);
  return renderer.getTextWidth(id, value, static_cast<EpdFontFamily::Style>(style));
}

std::vector<std::string> Page::wrap(Face face, const char* value, const int maxWidth, const int maxLines) const {
  int style = 0;
  const int id = fontFor(face, value, style);
  return renderer.wrappedText(id, value, maxWidth, maxLines, static_cast<EpdFontFamily::Style>(style));
}

void Page::text(Face face, const int x, const int baseline, const char* value, const Align align, const bool black,
                const int maxWidth) const {
  int styleBits = 0;
  const int id = fontFor(face, value, styleBits);
  const auto style = static_cast<EpdFontFamily::Style>(styleBits);
  const std::string fitted = renderer.truncatedText(id, value, maxWidth, style);
  const int drawn = renderer.getTextWidth(id, fitted.c_str(), style);
  const int left = align == Align::Left ? x : align == Align::Right ? x - drawn : x - drawn / 2;
  renderer.drawText(id, originX + left, originY + baseline - renderer.getFontAscenderSize(id), fitted.c_str(), black,
                    style);
}

void Page::leader(const int x0, const int x1, const int baseline, const Face labelFace, const char* label,
                  const Face valueFace, const char* value) const {
  const int valueWidth = width(valueFace, value);
  text(labelFace, x0, baseline, label, Align::Left, true, x1 - x0 - valueWidth - 16);
  text(valueFace, x1, baseline, value, Align::Right);
  for (int x = x0 + width(labelFace, label) + 8; x < x1 - valueWidth - 8; x += 8) fill(x, baseline - 3, 2, 2);
}

void Page::art(const receipt_art::Art& picture, const bool black) const {
  for (int row = 0; row < picture.height; ++row) {
    for (int column = 0; column < picture.width; ++column) {
      if (artBit(picture.bits, row * picture.width + column)) {
        renderer.drawPixel(originX + picture.x + column, originY + picture.y + row, black);
      }
    }
  }
}

void Page::artAt(const receipt_art::Art& picture, const int cx, const int cy, const bool black) const {
  receipt_art::Art placed = picture;
  placed.x = static_cast<int16_t>(cx - picture.width / 2);
  placed.y = static_cast<int16_t>(cy - picture.height / 2);
  art(placed, black);
}

void Page::screen(const bool black) const {
  renderer.fillRect(0, 0, renderer.getScreenWidth(), renderer.getScreenHeight(), black);
}

void Page::fill(const int x, const int y, const int w, const int h, const bool black) const {
  renderer.fillRect(originX + x, originY + y, w, h, black);
}

void Page::frame(const int x, const int y, const int w, const int h, const int thickness) const {
  fill(x, y, w, thickness);
  fill(x, y + h - thickness, w, thickness);
  fill(x, y, thickness, h);
  fill(x + w - thickness, y, thickness, h);
}

void Page::line(const int x0, const int y0, const int x1, const int y1, const int lineWidth, const bool black) const {
  renderer.drawLine(originX + x0, originY + y0, originX + x1, originY + y1, lineWidth, black);
}

void Page::roundFill(const int x, const int y, const int w, const int h, const int radius, const bool black) const {
  renderer.fillRoundedRect(originX + x, originY + y, w, h, radius, black ? Color::Black : Color::White);
}

void Page::roundFrame(const int x, const int y, const int w, const int h, const int radius, const int thickness) const {
  renderer.drawRoundedRect(originX + x, originY + y, w, h, thickness, radius, true);
}

void Page::disc(const int cx, const int cy, const int radius, const bool black) const {
  roundFill(cx - radius, cy - radius, radius * 2, radius * 2, radius, black);
}

void Page::ring(const int cx, const int cy, const int radius, const int lineWidth) const {
  roundFrame(cx - radius, cy - radius, radius * 2, radius * 2, radius, lineWidth);
}

void Page::polygon(const int* xs, const int* ys, const int count, const bool black) const {
  constexpr int MAX_POINTS = 8;
  int px[MAX_POINTS];
  int py[MAX_POINTS];
  const int points = std::min(count, MAX_POINTS);
  for (int i = 0; i < points; ++i) {
    px[i] = originX + xs[i];
    py[i] = originY + ys[i];
  }
  renderer.fillPolygon(px, py, points, black);
}

void Page::dots(const int step, const bool black) const {
  for (int row = 0, y = 0; y < renderer.getScreenHeight(); ++row, y += step) {
    for (int x = (row % 2) * step / 2; x < renderer.getScreenWidth(); x += step) renderer.drawPixel(x, y, black);
  }
}

void Page::speckle(const int count, const bool black) const {
  uint32_t state = 5;
  for (int i = 0; i < count; ++i) {
    const int x = static_cast<int>(nextRandom(state) % PAGE_WIDTH);
    const int y = static_cast<int>(nextRandom(state) % PAGE_HEIGHT);
    renderer.drawPixel(originX + x, originY + y, black);
  }
}

void Page::dashes(const int x0, const int x1, const int y, const int dash, const int gap, const int thickness) const {
  for (int x = x0; x < x1; x += dash + gap) fill(x, y, std::min(dash, x1 - x), thickness);
}

void Page::wave(const int x0, const int x1, const int y) const {
  int lastY = y;
  for (int x = x0 + 2; x <= x1; x += 2) {
    const int next = y + static_cast<int>(lroundf(3.0f * sinf((x - x0) * 6.2831853f / 16.0f)));
    line(x - 2, lastY, x, next, 2);
    lastY = next;
  }
}

void Page::barcode(const int x0, const int x1, const int y, const int height, const uint32_t seed) const {
  uint32_t state = seed;
  for (int x = x0; x < x1 - 4;) {
    const int bar = 2 + static_cast<int>(nextRandom(state) % 3);
    fill(x, y, bar, height);
    x += bar + 2 + static_cast<int>(nextRandom(state) % 3);
  }
}

void Page::stamp(const int cx, const int cy, const int degrees, const int w, const int h, const StampLine* lines,
                 const size_t count) const {
  // Composed flat in a 1-bit buffer (about 2 KB), then turned onto the page.
  const int bufferWidth = w + 8;
  const int bufferHeight = h + 8;
  auto ink = makeUniqueNoThrow<uint8_t[]>((bufferWidth * bufferHeight + 7) / 8);
  if (!ink) {
    LOG_ERR("SLP", "No memory for a receipt stamp");
    return;
  }
  const auto set = [&](const int x, const int y, const bool on) {
    if (x < 0 || y < 0 || x >= bufferWidth || y >= bufferHeight) return;
    const int index = y * bufferWidth + x;
    if (on) {
      ink[index / 8] |= 0x80 >> (index % 8);
    } else {
      ink[index / 8] &= ~(0x80 >> (index % 8));
    }
  };

  for (int y = 0; y < bufferHeight; ++y) {
    for (int x = 0; x < bufferWidth; ++x) {
      const bool outer = insideRounded(x, y, 4, 4, w + 3, h + 3, 8) && !insideRounded(x, y, 8, 8, w - 1, h - 1, 4);
      const bool inner = insideRounded(x, y, 11, 11, w - 4, h - 4, 4) && !insideRounded(x, y, 12, 12, w - 5, h - 5, 3);
      if (outer || inner) set(x, y, true);
    }
  }

  const EpdFont& font = FACES[static_cast<int>(Face::Stamp)];
  for (size_t i = 0; i < count; ++i) {
    if (!covers(font, lines[i].text)) continue;  // Printed upright below.
    int pen = (bufferWidth * 16 - width(Face::Stamp, lines[i].text) * 16) / 2;
    const auto* bytes = reinterpret_cast<const unsigned char*>(lines[i].text);
    while (const uint32_t cp = utf8NextCodepoint(&bytes)) {
      EpdGlyph decoded;
      const EpdGlyph* glyph = font.getGlyph(decoded, cp);
      if (!glyph) continue;
      const uint8_t* bits = font.data->bitmap + glyph->dataOffset;
      for (int row = 0; row < glyph->height; ++row) {
        for (int column = 0; column < glyph->width; ++column) {
          if (artBit(bits, row * glyph->width + column)) {
            set((pen + 8) / 16 + glyph->left + column, bufferHeight / 2 + lines[i].baseline - glyph->top + row, true);
          }
        }
      }
      pen += glyph->advanceX;
    }
  }

  uint32_t state = 3;
  for (int i = 0; i < w * h / 55; ++i) {
    const int x = static_cast<int>(nextRandom(state) % bufferWidth);
    const int y = static_cast<int>(nextRandom(state) % bufferHeight);
    set(x, y, false);
    set(x + 1, y, false);
  }

  const float radians = degrees * 3.14159265f / 180.0f;
  const float c = cosf(radians);
  const float s = sinf(radians);
  const int halfWidth = static_cast<int>(fabsf(bufferWidth * c) + fabsf(bufferHeight * s)) / 2 + 1;
  const int halfHeight = static_cast<int>(fabsf(bufferWidth * s) + fabsf(bufferHeight * c)) / 2 + 1;
  for (int dy = -halfHeight; dy <= halfHeight; ++dy) {
    for (int dx = -halfWidth; dx <= halfWidth; ++dx) {
      const int u = static_cast<int>(lroundf(c * dx - s * dy + bufferWidth / 2.0f));
      const int v = static_cast<int>(lroundf(s * dx + c * dy + bufferHeight / 2.0f));
      if (u < 0 || v < 0 || u >= bufferWidth || v >= bufferHeight) continue;
      if (artBit(ink.get(), v * bufferWidth + u)) renderer.drawPixel(originX + cx + dx, originY + cy + dy, true);
    }
  }

  for (size_t i = 0; i < count; ++i) {
    if (!covers(font, lines[i].text)) {
      text(Face::Stamp, cx, cy + lines[i].baseline, lines[i].text, Align::Centre, true, w - 12);
    }
  }
}

void Page::paper(const int left, const int w, const int top, const int bottom, const bool black) const {
  fill(left, top, w, bottom - top, black);
  for (int x = left; x < left + w; x += 24) {
    const int xs[3] = {x, x + 12, x + 24};
    const int upper[3] = {top, top - 6, top};
    const int lower[3] = {bottom - 1, bottom + 6, bottom - 1};
    polygon(xs, upper, 3, black);
    polygon(xs, lower, 3, black);
  }
}

void Page::paperEdge(const int left, const int w, const int top, const int bottom) const {
  for (int x = left; x < left + w; x += 24) {
    line(x, top, x + 12, top - 6);
    line(x + 12, top - 6, x + 24, top);
    line(x, bottom, x + 12, bottom + 6);
    line(x + 12, bottom + 6, x + 24, bottom);
  }
  line(left, top, left, bottom);
  line(left + w, top, left + w, bottom);
}

Books booksOf(const ReadingReceiptData& data) {
  Books books{};
  books.count = data.day ? ReceiptDay::topBooks(*data.day, books.top) : 0;
  return books;
}

int wordCountOf(const ReadingReceiptData& data) {
  return data.day ? static_cast<int>(ReceiptDay::wordCount(*data.day)) : 0;
}

unsigned pagesOf(const ReadingReceiptData& data) { return data.day ? static_cast<unsigned>(data.day->pages) : 0; }

unsigned long minutesFor(const uint32_t seconds) { return seconds == 0 ? 0 : std::max<uint32_t>(1, seconds / 60); }

void minutesText(char* out, const size_t size, const uint32_t seconds) {
  snprintf(out, size, tr(STR_RCPT_MINUTES_FORMAT), minutesFor(seconds));
}

void dateLabel(char* out, const size_t size, const ReadingStatsDate& date) {
  static constexpr StrId DAYS[] = {StrId::STR_STATS_MON, StrId::STR_STATS_TUE, StrId::STR_STATS_WED,
                                   StrId::STR_STATS_THU, StrId::STR_STATS_FRI, StrId::STR_STATS_SAT,
                                   StrId::STR_STATS_SUN};
  char shortDate[24];
  formatReadingStatsShortDate(date, shortDate, sizeof(shortDate));
  snprintf(out, size, "%s %s", I18N.get(DAYS[readingStatsDayOfWeekIndex(date) % 7]), shortDate);
}

void countText(char* out, const size_t size, const unsigned count, const StrId none, const StrId one,
               const StrId many) {
  if (count < 2) {
    snprintf(out, size, "%s", I18N.get(count == 0 ? none : one));
  } else {
    snprintf(out, size, I18N.get(many), count);
  }
}

void wordGrid(const Page& page, const ReadingReceiptData& data, const Face face, const int centre, const int baseline,
              const int pitch, const int column, const bool black) {
  const int count = wordCountOf(data);
  for (int i = 0; i < count; ++i) {
    const int row = i / 3;
    const int inRow = std::min(3, count - row * 3);
    const int x = centre + (i % 3) * column - (inRow - 1) * column / 2;
    page.text(face, x, baseline + row * pitch, data.day->words[i], Align::Centre, black, column - 8);
  }
}
}  // namespace receipt

void drawReadingReceipt(GfxRenderer& renderer, const ReceiptStyle style, const ReadingReceiptData& data) {
  const receipt::Page page(renderer);
  switch (style) {
    case ReceiptStyle::Bookshop:
      return receipt::drawBookshop(page, data);
    case ReceiptStyle::NightOwl:
      return receipt::drawNightOwl(page, data);
    case ReceiptStyle::Apothecary:
      return receipt::drawApothecary(page, data);
    case ReceiptStyle::Library:
      return receipt::drawLibrary(page, data);
    case ReceiptStyle::NightTrain:
      return receipt::drawNightTrain(page, data);
    case ReceiptStyle::MoonTab:
      return receipt::drawMoonTab(page, data);
  }
}
