#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "RecentBooksStore.h"

class GfxRenderer;
struct BookReadingStats;
struct GlobalReadingStats;
struct Rect;

// Dense Home screen: current book, reading time, a weekly chart, three recent
// covers and a shortcut row. HomeActivity owns input; this owns data and drawing.
namespace ReadingDashboard {

constexpr int kMaxBooks = 4;  // Current book plus three recent covers.
constexpr int kMaxShortcuts = 6;

enum class Shortcut : uint8_t { BrowseFiles, Library, Plugins, ReadingStats, FileTransfer, Settings };

struct Shortcuts {
  std::array<Shortcut, kMaxShortcuts> items{};
  int count = 0;
};

// Snapshot taken in onEnter() so that moving the selection never reads the SD card.
struct Data {
  std::array<uint32_t, 7> weekSeconds{};  // Monday first; days after today stay zero.
  std::array<float, kMaxBooks> progress{-1.0f, -1.0f, -1.0f, -1.0f};
  uint32_t todaySeconds = 0;
  uint32_t weekTotalSeconds = 0;
  uint32_t averageSeconds = 0;
  uint32_t timeLeftSeconds = 0;  // Current book; zero when unknown.
  uint16_t streakDays = 0;
  uint16_t chapter = 0;  // One-based; zero when unknown.
  uint16_t chapterCount = 0;
  bool hasAverage = false;
};

Shortcuts shortcuts(bool hasPlugins, bool trackStats);

Data load(const std::vector<RecentBook>& books, const BookReadingStats& currentStats, float currentProgress,
          const GlobalReadingStats& globalStats);

// The reader's own status bar (clock, date, battery as set) and the rule above area.
void drawHeader(const GfxRenderer& renderer, const Rect& header, const Rect& area);

// selected counts the books first (0..books-1), then the shortcuts.
void draw(GfxRenderer& renderer, const Rect& area, const std::vector<RecentBook>& books, const Data& data,
          const Shortcuts& actions, int selected);

// Creates thumbnails at the sizes draw() uses. Returns true if it drew a loading
// popup, so the caller must repaint.
bool generateMissingCovers(GfxRenderer& renderer, const Rect& area, const std::vector<RecentBook>& books);

}  // namespace ReadingDashboard
