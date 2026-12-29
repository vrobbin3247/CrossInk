#pragma once
#include <cstdint>

#include "activities/reader/ReadingStatsUtils.h"
#include "activities/reader/ReceiptDay.h"

class GfxRenderer;

// Sleep screens that show today's reading as a printed keepsake.
enum class ReceiptStyle : uint8_t { Bookshop, NightOwl, Apothecary, Library, NightTrain, MoonTab };

struct ReadingReceiptData {
  ReadingStatsDate date;
  const ReceiptDay::Day* day;  // Null when nothing was read today.
  uint32_t totalSeconds;
  uint16_t streak;
  uint32_t visits;  // Books opened on this reader, ever.
};

// Draws into the frame buffer. The caller displays it.
void drawReadingReceipt(GfxRenderer& renderer, ReceiptStyle style, const ReadingReceiptData& data);
