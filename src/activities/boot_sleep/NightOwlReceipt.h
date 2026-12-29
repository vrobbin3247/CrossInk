#pragma once
#include <cstdint>

#include "activities/reader/ReadingStatsUtils.h"
#include "activities/reader/ReceiptDay.h"

class GfxRenderer;

// The Night Owl café sleep screen: today's reading as a till receipt.
struct NightOwlReceiptData {
  ReadingStatsDate date;
  const ReceiptDay::Day* day;  // Null when nothing was read today.
  uint32_t totalSeconds;
  uint16_t streak;
};

// Draws into the frame buffer. The caller displays it.
void drawNightOwlReceipt(GfxRenderer& renderer, const NightOwlReceiptData& data);
