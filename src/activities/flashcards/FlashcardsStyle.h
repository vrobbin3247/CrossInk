#pragma once

#include <GfxRenderer.h>

#include <string>
#include <vector>

#include "fontIds.h"

#if CROSSINK_SCALABLE_FONTS
#include <ScalableBuiltins.h>
#endif

// Fonts and measurements shared by the flashcard layout and drawing.
namespace FlashcardsStyle {

constexpr int kMargin = 20;     // Same side margin as Home and the Library.
constexpr int kSheet = 6;       // Offset of each card stacked behind the front one.
constexpr int kPad = 24;        // Inside the card.
constexpr int kNumberGap = 30;  // Sense text starts this far right of its number.
constexpr int kBlockGap = 10;
constexpr int kChipHeight = 32;

// The firmware's Bitter outlines, at any point size.
inline int serif(const unsigned points) {
#if CROSSINK_SCALABLE_FONTS
  return scalableBuiltinReaderFontId(1, points);
#else
  return points >= 16   ? BITTER_16_FONT_ID
         : points >= 14 ? BITTER_14_FONT_ID
         : points >= 12 ? BITTER_12_FONT_ID
                        : BITTER_10_FONT_ID;
#endif
}

// The sans for meanings: Lexend's regular weight, lighter than the UI font.
inline int sans() {
#if CROSSINK_SCALABLE_FONTS
  return scalableBuiltinReaderFontId(0, 10);
#else
  return UI_10_FONT_ID;
#endif
}

// Greedy word wrap with a narrower first line, for text that follows a tag.
inline std::vector<std::string> wrap(const GfxRenderer& renderer, const int font, const std::string& text,
                                     const int firstWidth, const int width) {
  std::vector<std::string> lines;
  std::string line;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find(' ', start);
    if (end == std::string::npos) end = text.size();
    const std::string word = text.substr(start, end - start);
    start = end + 1;
    if (word.empty()) continue;
    const std::string longer = line.empty() ? word : line + ' ' + word;
    const int room = lines.empty() ? firstWidth : width;
    if (renderer.getTextWidth(font, longer.c_str()) <= room) {
      line = longer;
      continue;
    }
    // An empty first line is kept: the tag then has the line to itself.
    if (!line.empty() || lines.empty()) lines.push_back(line);
    line = renderer.truncatedText(font, word.c_str(), width);
  }
  if (!line.empty()) lines.push_back(line);
  return lines;
}

}  // namespace FlashcardsStyle
