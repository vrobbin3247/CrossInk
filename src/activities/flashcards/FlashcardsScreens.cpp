// The four flashcard screens.
#include <I18n.h>
#include <Utf8.h>

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "FlashcardsActivity.h"
#include "FlashcardsStyle.h"
#include "components/UITheme.h"

using namespace FlashcardsStyle;

namespace {
constexpr int kTitleBand = 34;  // Title, status bar and the rule, as in the Library.
constexpr int kRadius = 12;
constexpr auto kBold = EpdFontFamily::BOLD;
constexpr auto kItalic = EpdFontFamily::ITALIC;

void centered(const GfxRenderer& renderer, const Rect& box, const int font, const int y, const char* text,
              const EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  renderer.drawText(font, box.x + (box.width - renderer.getTextWidth(font, text, style)) / 2, y, text, true, style);
}

// Spaced-out capitals, as used for small captions. Returns the width.
int tracked(const GfxRenderer& renderer, const int x, const int y, const char* text, const int spacing,
            const bool draw) {
  int cursor = x;
  const auto* bytes = reinterpret_cast<const unsigned char*>(text);
  while (*bytes) {
    const auto* start = bytes;
    utf8NextCodepoint(&bytes);
    char glyph[5] = {};
    for (int i = 0; start + i < bytes && i < 4; ++i) glyph[i] = static_cast<char>(start[i]);
    if (draw) renderer.drawText(SMALL_FONT_ID, cursor, y, glyph, true, kBold);
    cursor += renderer.getTextAdvanceX(SMALL_FONT_ID, glyph, kBold) + spacing;
  }
  return cursor - x - spacing;
}

void trackedCentered(const GfxRenderer& renderer, const Rect& box, const int y, const char* text, const int spacing) {
  const int width = tracked(renderer, 0, y, text, spacing, false);
  tracked(renderer, box.x + (box.width - width) / 2, y, text, spacing, true);
}

void dottedLine(const GfxRenderer& renderer, const int x1, const int x2, const int y) {
  for (int x = x1; x < x2; x += 5) renderer.fillRect(x, y, 2, 1);
}

void dottedColumn(const GfxRenderer& renderer, const int x, const int y1, const int y2) {
  for (int y = y1; y < y2; y += 5) renderer.fillRect(x, y, 1, 2);
}

void dottedBox(const GfxRenderer& renderer, const Rect& box, const int corner) {
  dottedLine(renderer, box.x + corner, box.x + box.width - corner, box.y);
  dottedLine(renderer, box.x + corner, box.x + box.width - corner, box.y + box.height - 1);
  dottedColumn(renderer, box.x, box.y + corner, box.y + box.height - corner);
  dottedColumn(renderer, box.x + box.width - 1, box.y + corner, box.y + box.height - corner);
}

// A rule with a small diamond in the middle.
void diamondRule(const GfxRenderer& renderer, const int centerX, const int y) {
  renderer.fillRect(centerX - 66, y, 56, 1);
  renderer.fillRect(centerX + 11, y, 56, 1);
  renderer.drawLine(centerX - 4, y, centerX, y - 4);
  renderer.drawLine(centerX, y - 4, centerX + 4, y);
  renderer.drawLine(centerX + 4, y, centerX, y + 4);
  renderer.drawLine(centerX, y + 4, centerX - 4, y);
}

void hatch(const GfxRenderer& renderer, const Rect& box) {
  for (int y = box.y; y < box.y + box.height; ++y) {
    for (int x = box.x; x < box.x + box.width; ++x) {
      if ((x + y) % 4 == 0) renderer.drawPixel(x, y);
    }
  }
}

enum class Segment : uint8_t { Empty, Full, Hatched };

void segment(const GfxRenderer& renderer, const Rect& box, const Segment kind) {
  if (kind == Segment::Full) {
    renderer.fillRoundedRect(box.x, box.y, box.width, box.height, box.height / 2, Color::Black);
    return;
  }
  if (kind == Segment::Hatched) hatch(renderer, Rect{box.x + 2, box.y + 1, box.width - 4, box.height - 2});
  renderer.drawRoundedRect(box.x, box.y, box.width, box.height, 1, box.height / 2, true);
}

// "<" or ">", thinner when there is no page that way.
void chevron(const GfxRenderer& renderer, const int x, const int y, const int direction, const bool enabled) {
  const int width = enabled ? 2 : 1;
  renderer.drawLine(x, y - 5, x + 5 * direction, y, width, true);
  renderer.drawLine(x + 5 * direction, y, x, y + 5, width, true);
}

void checkBadge(const GfxRenderer& renderer, const int cx, const int cy) {
  constexpr int radius = 28;
  renderer.fillRoundedRect(cx - radius, cy - radius, 2 * radius, 2 * radius, radius, Color::Black);
  renderer.drawLine(cx - 13, cy + 1, cx - 4, cy + 10, 5, false);
  renderer.drawLine(cx - 4, cy + 10, cx + 13, cy - 8, 5, false);
  // Eight rays, as whole-pixel steps of a circle.
  constexpr int rays[8][2] = {{0, -10}, {7, -7}, {10, 0}, {7, 7}, {0, 10}, {-7, 7}, {-10, 0}, {-7, -7}};
  for (const auto& ray : rays) {
    renderer.drawLine(cx + ray[0] * 36 / 10, cy + ray[1] * 36 / 10, cx + ray[0] * 45 / 10, cy + ray[1] * 45 / 10, 2,
                      true);
  }
}

void upper(const char* text, char* out, const size_t length) {
  size_t i = 0;
  for (; text[i] && i + 1 < length; ++i) out[i] = static_cast<char>(toupper(static_cast<unsigned char>(text[i])));
  out[i] = '\0';
}

// The largest Bitter Bold size, from points down, that fits the text in width.
int fittingSerif(const GfxRenderer& renderer, const char* text, const int width, unsigned points) {
  while (points > 12 && renderer.getTextWidth(serif(points), text, kBold) > width) points -= 2;
  return serif(points);
}
}  // namespace

Rect FlashcardsActivity::cardRect() const {
  auto& theme = UITheme::getInstance();
  const Rect safe = theme.getScreenSafeArea(renderer, true, false);
  const Rect header = UITheme::getHeaderRect(renderer, theme.getMetrics().homeTopPadding);
  const int top = header.y + kTitleBand + renderer.getLineHeight(SMALL_FONT_ID) + 36;
  const int bottom = safe.y + safe.height - 8;
  return Rect{safe.x + kMargin, top, safe.width - 2 * kMargin - 2 * kSheet, bottom - top - 2 * kSheet};
}

int FlashcardsActivity::textWidth() const { return cardRect().width - 2 * kPad; }

// Between the rule under the word and the page controls.
int FlashcardsActivity::meaningHeight() const { return cardRect().height - 112 - 50; }

int FlashcardsActivity::blockHeight(const Block& block, const bool firstOnPage) const {
  const int lines = static_cast<int>(block.lines.size()) * renderer.getLineHeight(sans());
  switch (block.kind) {
    case Block::Kind::Heading:
      return renderer.getLineHeight(SMALL_FONT_ID) + (firstOnPage ? 8 : 20);
    case Block::Kind::Chip:
      return kChipHeight + kBlockGap;
    case Block::Kind::Sense:
    case Block::Kind::Text:
      break;
  }
  return lines + kBlockGap;
}

// The same heading as the Library: the title, with the status bar beside it.
void FlashcardsActivity::drawTitle() const {
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const Rect header = UITheme::getHeaderRect(renderer, UITheme::getInstance().getMetrics().homeTopPadding);
  const int left = safe.x + kMargin;
  const int right = safe.x + safe.width - kMargin;

  renderer.drawText(UI_12_FONT_ID, left, header.y - 2, tr(STR_FLASHCARDS), true, kBold);
  const int titleEnd = left + renderer.getTextWidth(UI_12_FONT_ID, tr(STR_FLASHCARDS), kBold) + 16;
  constexpr int statusPadding = 12;  // The status bar pads its bounds.
  const Rect bounds{titleEnd - statusPadding, header.y, right - titleEnd + 2 * statusPadding, header.height};
  GUI.drawDisplayStatusBar(renderer, header.y, &bounds);
  renderer.fillRect(left, header.y + kTitleBand, right - left, 2);
}

// "Card 1 of 3" and one segment per card: solid once known, hatched if missed.
void FlashcardsActivity::drawRoundBar() const {
  const Rect card = cardRect();
  const int width = card.width + 2 * kSheet;
  const Rect header = UITheme::getHeaderRect(renderer, UITheme::getInstance().getMetrics().homeTopPadding);
  const int top = header.y + kTitleBand + 10;
  const bool done = state == State::Summary;

  char text[48];
  snprintf(text, sizeof(text), done ? tr(STR_FLASHCARDS_REVIEWED_FORMAT) : tr(STR_FLASHCARDS_CARD_FORMAT),
           done ? roundWords : position + 1, done ? roundWords : queued);
  renderer.drawText(SMALL_FONT_ID, card.x, top, text, true, kBold);
  snprintf(text, sizeof(text), tr(STR_FLASHCARDS_GOT_FORMAT), got);
  renderer.drawText(SMALL_FONT_ID, card.x + width - renderer.getTextWidth(SMALL_FONT_ID, text, kBold), top, text, true,
                    kBold);

  // At the end there is one segment per word, not per card shown.
  const int count = std::max(1, done ? roundWords : queued);
  const int gap = count > 20 ? 2 : 6;
  const int barTop = top + renderer.getLineHeight(SMALL_FONT_ID) + 6;
  for (int i = 0; i < count; ++i) {
    const int x = card.x + i * (width + gap) / count;
    const int next = card.x + (i + 1) * (width + gap) / count;
    Segment kind = Segment::Empty;
    if (done) {
      kind = missed.test(queue[i]) ? Segment::Hatched : Segment::Full;
    } else if (i <= position) {
      kind = i < position && wrong[i] ? Segment::Hatched : Segment::Full;
    }
    segment(renderer, Rect{x, barTop, next - x - gap, 6}, kind);
  }
}

void FlashcardsActivity::drawDeck(const Rect& card, const bool dottedInset) const {
  for (int sheet = 2; sheet >= 0; --sheet) {
    const Rect box{card.x + sheet * kSheet, card.y + sheet * kSheet, card.width, card.height};
    renderer.fillRoundedRect(box.x, box.y, box.width, box.height, kRadius, Color::White);
    renderer.drawRoundedRect(box.x, box.y, box.width, box.height, sheet == 0 ? 2 : 1, kRadius, true);
  }
  if (!dottedInset) return;
  const Rect inset{card.x + 11, card.y + 11, card.width - 22, card.height - 22};
  dottedBox(renderer, inset, 6);
  for (const int x : {inset.x + 6, inset.x + inset.width - 9}) {
    for (const int y : {inset.y + 6, inset.y + inset.height - 9}) renderer.fillRect(x, y, 3, 3);
  }
}

// How well the word is known: a label on the left, one square per box on the right.
void FlashcardsActivity::drawCardTop(const Rect& card) const {
  const int index = queue[position];
  const uint8_t box = deck->box(index);
  const char* label = deck->isNew(index)             ? tr(STR_FLASHCARDS_NEW)
                      : box == 0                     ? tr(STR_FLASHCARDS_MISSED)
                      : box < FlashcardDeck::kTopBox ? tr(STR_FLASHCARDS_LEARNING)
                                                     : tr(STR_FLASHCARDS_KNOWN);
  const int height = renderer.getLineHeight(SMALL_FONT_ID) + 4;
  const int width = renderer.getTextWidth(SMALL_FONT_ID, label, kBold) + 18;
  renderer.fillRoundedRect(card.x + kPad, card.y + 22, width, height, 5, Color::Black);
  renderer.drawText(SMALL_FONT_ID, card.x + kPad + 9, card.y + 24, label, false, kBold);

  constexpr int pip = 12;
  int x = card.x + card.width - kPad - FlashcardDeck::kTopBox * (pip + 3) + 3;
  for (int i = 0; i < FlashcardDeck::kTopBox; ++i, x += pip + 3) {
    const int y = card.y + 22 + (height - pip) / 2;
    if (i < box) {
      renderer.fillRoundedRect(x, y, pip, pip, 2, Color::Black);
    } else {
      renderer.drawRoundedRect(x, y, pip, pip, 1, 2, true);
    }
  }
}

void FlashcardsActivity::drawFront(const Rect& card) const {
  drawCardTop(card);
  const Rect inner{card.x + kPad, card.y, card.width - 2 * kPad, card.height};
  const char* word = deck->wordAt(queue[position]);
  const int centerX = card.x + card.width / 2;
  const int middle = card.y + card.height * 42 / 100;

  const int wordFont = fittingSerif(renderer, word, inner.width, 28);
  const int wordHeight = renderer.getLineHeight(wordFont);
  trackedCentered(renderer, inner, middle - wordHeight / 2 - 30, tr(STR_FLASHCARDS_VOCABULARY), 4);
  centered(renderer, inner, wordFont, middle - wordHeight / 2,
           renderer.truncatedText(wordFont, word, inner.width, kBold).c_str(), kBold);
  int y = middle + wordHeight / 2 + 14;
  diamondRule(renderer, centerX, y);
  centered(renderer, inner, serif(10), y + 18, tr(STR_FLASHCARDS_RECALL), kItalic);

  const int hintY = card.y + card.height - 56;
  dottedLine(renderer, card.x + 62, card.x + card.width - 62, hintY);
  centered(renderer, inner, SMALL_FONT_ID, hintY + 12, tr(STR_FLASHCARDS_REVEAL_HINT));
}

void FlashcardsActivity::drawBack(const Rect& card) const {
  drawCardTop(card);
  const int left = card.x + kPad;
  const int width = textWidth();
  const int right = left + width;
  const int bodyLine = renderer.getLineHeight(sans());
  const int smallLine = renderer.getLineHeight(SMALL_FONT_ID);

  // The word, with "definition" or "continued" sharing its baseline.
  const char* note = page == 0 ? tr(STR_FLASHCARDS_DEFINITION) : tr(STR_FLASHCARDS_CONTINUED);
  const int noteFont = serif(10);
  const int noteWidth = renderer.getTextWidth(noteFont, note, kItalic);
  const int wordFont = fittingSerif(renderer, deck->wordAt(queue[position]), width - noteWidth - 12, 16);
  const auto word = renderer.truncatedText(wordFont, deck->wordAt(queue[position]), width - noteWidth - 12, kBold);
  constexpr int ruleY = 98;
  const int baseline = card.y + ruleY - 10;
  renderer.drawText(wordFont, left, baseline - renderer.getFontAscenderSize(wordFont), word.c_str(), true, kBold);
  renderer.drawText(noteFont, right - noteWidth, baseline - renderer.getFontAscenderSize(noteFont), note, true,
                    kItalic);
  renderer.fillRect(left, card.y + ruleY, width, 2);

  int y = card.y + ruleY + 14;
  // A section heading with a dotted rule to the edge.
  const auto heading = [&](const std::string& label, const bool continued, const bool firstOnPage) {
    if (!firstOnPage) y += 12;
    int end = left + tracked(renderer, left, y, label.c_str(), 1, true) + 8;
    if (continued) {
      renderer.drawText(SMALL_FONT_ID, end, y, tr(STR_FLASHCARDS_CONT));
      end += renderer.getTextWidth(SMALL_FONT_ID, tr(STR_FLASHCARDS_CONT)) + 10;
    }
    dottedLine(renderer, end, right, y + smallLine / 2 + 1);
    y += smallLine + 8;
  };

  const int pages = static_cast<int>(pageStarts.size());
  const size_t first = pageStarts[page];
  const size_t last = page + 1 < pages ? pageStarts[page + 1] : meaning.size();
  bool top = true;
  if (first > 0 && meaning[first].kind != Block::Kind::Heading) {
    for (size_t i = first; i-- > 0;) {
      if (meaning[i].kind != Block::Kind::Heading) continue;
      heading(meaning[i].label, true, true);
      top = false;
      break;
    }
  }

  const int footerRule = card.y + card.height - 50;
  for (size_t i = first; i < last; ++i) {
    const Block& block = meaning[i];
    if (block.kind == Block::Kind::Heading) {
      heading(block.label, false, top);
    } else if (block.kind == Block::Kind::Chip) {
      const int x = left + kNumberGap;
      const int labelWidth = renderer.getTextWidth(noteFont, block.label.c_str(), kItalic);
      const auto value =
          renderer.truncatedText(sans(), block.lines[0].c_str(), right - x - labelWidth - 46, kBold);
      const int valueWidth = renderer.getTextWidth(sans(), value.c_str(), kBold);
      dottedBox(renderer, Rect{x, y, labelWidth + valueWidth + 46, kChipHeight}, 5);
      renderer.drawText(noteFont, x + 12, y + (kChipHeight - renderer.getLineHeight(noteFont)) / 2,
                        block.label.c_str(), true, kItalic);
      renderer.fillRect(x + labelWidth + 23, y + 8, 1, kChipHeight - 16);
      renderer.drawText(sans(), x + labelWidth + 34, y + (kChipHeight - bodyLine) / 2, value.c_str(), true,
                        kBold);
      y += kChipHeight + kBlockGap;
    } else {
      int x = left;
      int firstLineX = left;
      if (block.kind == Block::Kind::Sense) {
        char number[8];
        snprintf(number, sizeof(number), "%u.", static_cast<unsigned>(block.number));
        renderer.drawText(serif(9), left, y + renderer.getFontAscenderSize(sans()) - renderer.getFontAscenderSize(serif(9)),
                          number, true, kBold);
        x = firstLineX = left + kNumberGap;
        if (!block.label.empty()) {
          const int tagWidth = renderer.getTextWidth(SMALL_FONT_ID, block.label.c_str()) + 14;
          renderer.drawRoundedRect(x, y + 2, tagWidth, smallLine, 1, 5, true);
          renderer.drawText(SMALL_FONT_ID, x + 7, y + 2, block.label.c_str());
          firstLineX += tagWidth + 6;
        }
      }
      for (size_t line = 0; line < block.lines.size() && y + bodyLine <= footerRule; ++line, y += bodyLine) {
        renderer.drawText(sans(), line == 0 ? firstLineX : x, y, block.lines[line].c_str());
      }
      y += kBlockGap;
    }
    top = false;
  }

  dottedLine(renderer, left, right, footerRule);
  if (pages <= 1) return;
  const int rowY = footerRule + 26;
  constexpr int dot = 9;
  constexpr int step = 17;
  const int shown = std::min(pages, 6);
  int x = card.x + (card.width - (shown * step - (step - dot))) / 2;
  chevron(renderer, x - 16, rowY, -1, page > 0);
  for (int i = 0; i < shown; ++i, x += step) {
    if (i == std::min(page, shown - 1)) {
      renderer.fillRoundedRect(x, rowY - dot / 2, dot, dot, dot / 2, Color::Black);
    } else {
      renderer.drawRoundedRect(x, rowY - dot / 2, dot, dot, 1, dot / 2, true);
    }
  }
  chevron(renderer, x + 8, rowY, 1, page + 1 < pages);
  char text[16];
  snprintf(text, sizeof(text), "%d / %d", page + 1, pages);
  renderer.drawText(SMALL_FONT_ID, right - renderer.getTextWidth(SMALL_FONT_ID, text, kBold), rowY - smallLine / 2, text,
                    true, kBold);
}

void FlashcardsActivity::drawSummary(const Rect& card) const {
  const Rect inner{card.x + kPad + 8, card.y, card.width - 2 * kPad - 16, card.height};
  const int centerX = card.x + card.width / 2;
  const int missedWords = static_cast<int>(missed.count());
  const int known = roundWords - missedWords;
  // Positions are the mockup's, on a card 642 tall.
  const auto at = [&card](const int offset) { return card.y + offset * card.height / 642; };
  char text[64];

  checkBadge(renderer, centerX, at(130));
  const int titleFont = fittingSerif(renderer, tr(STR_FLASHCARDS_ROUND_DONE), inner.width, 18);
  centered(renderer, inner, titleFont, at(194), tr(STR_FLASHCARDS_ROUND_DONE), kBold);
  snprintf(text, sizeof(text), tr(STR_FLASHCARDS_MASTERED_FORMAT), known, roundWords);
  centered(renderer, inner, serif(10), at(250), text, kItalic);
  diamondRule(renderer, centerX, at(298));

  // Three figures between two rules.
  const int tableTop = at(328);
  const int tableBottom = at(428);
  renderer.fillRect(inner.x, tableTop, inner.width, 2);
  renderer.fillRect(inner.x, tableBottom, inner.width, 2);
  const char* captions[] = {tr(STR_FLASHCARDS_WORDS), tr(STR_FLASHCARDS_GOT_IT), tr(STR_FLASHCARDS_MISSED_COUNT)};
  const int counts[] = {roundWords, known, missedWords};
  const int column = inner.width / 3;
  for (int i = 0; i < 3; ++i) {
    const Rect cell{inner.x + i * column, card.y, column, card.height};
    char caption[24];
    upper(captions[i], caption, sizeof(caption));
    trackedCentered(renderer, cell, tableTop + 14, caption, 1);
    snprintf(text, sizeof(text), "%d", counts[i]);
    centered(renderer, cell, serif(14), tableTop + 46, text, kBold);
    if (i > 0) dottedColumn(renderer, cell.x, tableTop + 12, tableBottom - 10);
  }

  // Accuracy: the share of words known at the first try.
  const int percent = roundWords > 0 ? (known * 100 + roundWords / 2) / roundWords : 0;
  renderer.drawText(SMALL_FONT_ID, inner.x, at(454), tr(STR_FLASHCARDS_ACCURACY), true, kBold);
  snprintf(text, sizeof(text), "%d%%", percent);
  renderer.drawText(SMALL_FONT_ID, inner.x + inner.width - renderer.getTextWidth(SMALL_FONT_ID, text, kBold), at(454),
                    text, true, kBold);
  const int barTop = at(454) + renderer.getLineHeight(SMALL_FONT_ID) + 6;
  const int knownWidth = roundWords > 0 ? inner.width * known / roundWords : 0;
  if (known > 0) segment(renderer, Rect{inner.x, barTop, knownWidth - (missedWords > 0 ? 4 : 0), 10}, Segment::Full);
  if (missedWords > 0) {
    segment(renderer, Rect{inner.x + knownWidth, barTop, inner.width - knownWidth, 10}, Segment::Hatched);
  }

  // Legend.
  char knownText[32];
  char missedText[32];
  snprintf(knownText, sizeof(knownText), tr(STR_FLASHCARDS_GOT_COUNT_FORMAT), known);
  snprintf(missedText, sizeof(missedText), tr(STR_FLASHCARDS_MISSED_COUNT_FORMAT), missedWords);
  const int knownTextWidth = renderer.getTextWidth(SMALL_FONT_ID, knownText);
  const int legendWidth = 17 + knownTextWidth + 30 + 17 + renderer.getTextWidth(SMALL_FONT_ID, missedText);
  const int legendY = barTop + 22;
  const int swatchY = legendY + renderer.getLineHeight(SMALL_FONT_ID) / 2 - 5;
  int x = centerX - legendWidth / 2;
  renderer.fillRoundedRect(x, swatchY, 11, 11, 2, Color::Black);
  renderer.drawText(SMALL_FONT_ID, x + 17, legendY, knownText);
  x += 17 + knownTextWidth + 30;
  hatch(renderer, Rect{x + 1, swatchY + 1, 9, 9});
  renderer.drawRoundedRect(x, swatchY, 11, 11, 1, 2, true);
  renderer.drawText(SMALL_FONT_ID, x + 17, legendY, missedText);

  const int hintY = card.y + card.height - 58;
  dottedLine(renderer, card.x + 62, card.x + card.width - 62, hintY);
  centered(renderer, inner, SMALL_FONT_ID, hintY + 12,
           missedWords == 0   ? tr(STR_FLASHCARDS_ANOTHER_HINT)
           : missedWords == 1 ? tr(STR_FLASHCARDS_REVIEW_ONE_HINT)
                              : tr(STR_FLASHCARDS_REVIEW_MANY_HINT));
}

void FlashcardsActivity::drawMessage(const Rect& card, const char* title, const char* detail) const {
  const Rect inner{card.x + kPad, card.y, card.width - 2 * kPad, card.height};
  int y = card.y + card.height / 3;
  const int titleFont = fittingSerif(renderer, title, inner.width, 18);
  centered(renderer, inner, titleFont, y, title, kBold);
  y += renderer.getLineHeight(titleFont) + 18;
  diamondRule(renderer, card.x + card.width / 2, y);
  y += 24;
  for (const auto& line : renderer.wrappedText(UI_10_FONT_ID, detail, inner.width, 4)) {
    centered(renderer, inner, UI_10_FONT_ID, y, line.c_str());
    y += renderer.getLineHeight(UI_10_FONT_ID);
  }
}

void FlashcardsActivity::render(RenderLock&&) {
  renderer.clearScreen();
  drawTitle();
  const bool inRound = state == State::Front || state == State::Back;
  if (inRound || state == State::Summary) drawRoundBar();
  const Rect card = cardRect();
  drawDeck(card, state != State::Back);

  const char* confirm = "";
  const char* left = "";
  const char* right = "";
  switch (state) {
    case State::Front:
      drawFront(card);
      confirm = tr(STR_FLASHCARDS_SHOW);
      break;
    case State::Back:
      drawBack(card);
      left = tr(STR_FLASHCARDS_AGAIN);
      right = tr(STR_FLASHCARDS_GOT_IT);
      break;
    case State::Summary:
      drawSummary(card);
      confirm = tr(STR_FLASHCARDS_MORE);
      break;
    case State::NoWords:
      drawMessage(card, tr(STR_FLASHCARDS_NO_WORDS), tr(STR_FLASHCARDS_NO_WORDS_HINT));
      break;
    case State::NoDictionary:
      drawMessage(card, tr(STR_DICT_NO_DICT_SET), tr(STR_FLASHCARDS_NO_DICTIONARY_HINT));
      break;
  }

  // A missing label, rather than an empty one, draws no button at all.
  const auto hints = mappedInput.mapLabels(tr(STR_HOME), confirm, left, right);
  const auto used = [](const char* label) { return label && label[0] ? label : nullptr; };
  GUI.drawButtonHints(renderer, used(hints.btn1), used(hints.btn2), used(hints.btn3), used(hints.btn4));
  renderer.displayBuffer();
}
