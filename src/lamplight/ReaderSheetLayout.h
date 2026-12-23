#pragma once

#include <algorithm>

// Where the parts of the reader's sheet go. The sheet stands on the lower edge of the screen,
// and its upper edge lies between two lines of the page. docs/lamplight/spec.md, "Reader".
namespace lamplight {

struct ReaderSheetLayout {
  static constexpr int TILE_HEIGHT = 64;
  static constexpr int ROW_HEIGHT = 64;
  static constexpr int TOUCH = 56;  // the least height that a finger hits

  int top = 0;
  int tiles = 0;     // top of the row Contents, Text, More
  int heading = 0;   // baseline of the first line
  int track = 0;     // the middle of the track; 0 = there is none
  int words = 0;     // baseline of the time that is left
  int rows = 0;      // top of the first row
  int rowCount = 0;  // rows on one page of the list

  // Only the time and the tiles, and with `chapters` also a way through them.
  static ReaderSheetLayout toolbar(const int screenHeight, const bool chapters) {
    ReaderSheetLayout sheet;
    sheet.tiles = screenHeight - 104;
    sheet.words = sheet.tiles - 26;
    if (chapters) {
      sheet.track = sheet.tiles - 88;
      sheet.heading = sheet.track - 37;
    }
    sheet.top = betweenLines((chapters ? sheet.heading : sheet.words) - 54);
    return sheet;
  }

  // A heading, maybe a track, and as many of `count` rows as leave some of the page in sight.
  static ReaderSheetLayout panel(const int screenHeight, const int count, const bool withTrack) {
    ReaderSheetLayout sheet;
    sheet.tiles = screenHeight - 104;
    const int most = (sheet.tiles - LEAST_PAGE - ABOVE_ROWS - (withTrack ? TRACK_ROOM : 0)) / ROW_HEIGHT;
    sheet.rowCount = std::clamp(count, 1, std::max(most, 1));
    sheet.rows = sheet.tiles - BELOW_ROWS - sheet.rowCount * ROW_HEIGHT;
    if (withTrack) sheet.track = sheet.rows - 40;
    sheet.heading = withTrack ? sheet.track - 34 : sheet.rows - 18;
    sheet.top = betweenLines(sheet.heading - 40);
    return sheet;
  }

  // The lowest place at or above `y` just under the letters of a line, 0 = above all of them.
  // `first` is that place under the first line of the page.
  static constexpr int underALine(const int y, const int first, const int step) {
    return y < first || step <= 0 ? 0 : first + (y - first) / step * step;
  }

  int pages(const int count) const { return std::max(1, (count + rowCount - 1) / std::max(rowCount, 1)); }

 private:
  static constexpr int LEAST_PAGE = 96;
  static constexpr int BELOW_ROWS = 16;
  static constexpr int ABOVE_ROWS = 58 + BELOW_ROWS;
  static constexpr int TRACK_ROOM = 56;

  // With the type that the page has at first.
  static constexpr int betweenLines(const int y) { return underALine(y, 62 + 9, 34); }
};

}  // namespace lamplight
