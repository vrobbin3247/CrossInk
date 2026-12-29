#pragma once
#include <I18n.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ReadingReceipt.h"

class GfxRenderer;

// What the six designs share. Everything is in page coordinates on a 480 x 800 page, centred on
// larger screens; text is placed by its baseline.
namespace receipt_art {
struct Art;
}

namespace receipt {
constexpr int PAGE_WIDTH = 480;
constexpr int PAGE_HEIGHT = 800;
constexpr int MIDDLE = PAGE_WIDTH / 2;

// The receipts' own 1-bit faces.
enum class Face : uint8_t { Bold, Italic, Script, Big, Numeral, Stamp };
enum class Align : uint8_t { Left, Centre, Right };

struct StampLine {
  const char* text;
  int baseline;  // From the stamp's centre.
};

class Page {
 public:
  explicit Page(GfxRenderer& renderer);
  ~Page();
  Page(const Page&) = delete;
  Page& operator=(const Page&) = delete;

  // Text a receipt face cannot show uses the UI font.
  void text(Face face, int x, int baseline, const char* value, Align align = Align::Left, bool black = true,
            int maxWidth = 380) const;
  int width(Face face, const char* value) const;
  std::vector<std::string> wrap(Face face, const char* value, int maxWidth, int maxLines) const;
  // Label, dot leader, value.
  void leader(int x0, int x1, int baseline, Face labelFace, const char* label, Face valueFace, const char* value) const;

  void art(const receipt_art::Art& picture, bool black = true) const;
  void artAt(const receipt_art::Art& picture, int cx, int cy, bool black = true) const;

  void screen(bool black) const;
  void fill(int x, int y, int width, int height, bool black = true) const;
  void frame(int x, int y, int width, int height, int thickness) const;
  void line(int x0, int y0, int x1, int y1, int width = 1, bool black = true) const;
  void disc(int cx, int cy, int radius, bool black = true) const;
  void ring(int cx, int cy, int radius, int width = 2) const;
  void roundFill(int x, int y, int width, int height, int radius, bool black) const;
  void roundFrame(int x, int y, int width, int height, int radius, int thickness) const;
  void polygon(const int* xs, const int* ys, int count, bool black) const;
  void dots(int step, bool black) const;      // A staggered dot screen over the whole display.
  void speckle(int count, bool black) const;  // Scattered specks, the same every time.
  void dashes(int x0, int x1, int y, int dash, int gap, int thickness = 2) const;
  void wave(int x0, int x1, int y) const;
  void barcode(int x0, int x1, int y, int height, uint32_t seed) const;
  // A tilted double-ruled rubber stamp with worn ink. Positive degrees turn anticlockwise.
  void stamp(int cx, int cy, int degrees, int width, int height, const StampLine* lines, size_t count) const;
  // A torn-off strip of till paper with 24 px teeth; `width` is a multiple of 24.
  void paper(int left, int width, int top, int bottom, bool black) const;
  void paperEdge(int left, int width, int top, int bottom) const;

 private:
  GfxRenderer& renderer;
  int originX;
  int originY;
  int fontFor(Face& face, const char* value, int& style) const;
};

// Today's two most read books.
struct Books {
  const ReceiptDay::Book* top[ReceiptDay::SHOWN_BOOKS];
  size_t count;
};
Books booksOf(const ReadingReceiptData& data);
int wordCountOf(const ReadingReceiptData& data);
unsigned pagesOf(const ReadingReceiptData& data);
// Any reading at all counts as a minute, so a total never reads 0 beside a book's 1.
unsigned long minutesFor(uint32_t seconds);
void minutesText(char* out, size_t size, uint32_t seconds);
void dateLabel(char* out, size_t size, const ReadingStatsDate& date);  // "Tue Dec 29"
// Picks the wording for none, one or many. `many` takes a %u.
void countText(char* out, size_t size, unsigned count, StrId none, StrId one, StrId many);
// Today's words, three to a row; a short last row is centred.
void wordGrid(const Page& page, const ReadingReceiptData& data, Face face, int centre, int baseline, int pitch,
              int column, bool black = true);
inline int wordRows(const int words) { return (words + 2) / 3; }

void drawBookshop(const Page& page, const ReadingReceiptData& data);
void drawNightOwl(const Page& page, const ReadingReceiptData& data);
void drawApothecary(const Page& page, const ReadingReceiptData& data);
void drawLibrary(const Page& page, const ReadingReceiptData& data);
void drawNightTrain(const Page& page, const ReadingReceiptData& data);
void drawMoonTab(const Page& page, const ReadingReceiptData& data);
}  // namespace receipt
