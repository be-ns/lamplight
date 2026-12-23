#include <gtest/gtest.h>

#include "lamplight/ReaderSheetLayout.h"

using Sheet = lamplight::ReaderSheetLayout;

namespace {
constexpr int UPRIGHT = 800;
constexpr int ON_ITS_SIDE = 480;

// The baselines of the page are 62, 96 and so on; letters reach 8 px below them.
void expectBetweenLines(const Sheet& sheet) { EXPECT_EQ((sheet.top - 62) % 34, 9) << sheet.top; }

TEST(ReaderSheet, NeverCutsALineOfThePage) {
  for (const int height : {UPRIGHT, ON_ITS_SIDE}) {
    for (const bool chapters : {false, true}) expectBetweenLines(Sheet::toolbar(height, chapters));
    for (int rows = 1; rows < 40; ++rows) {
      for (const bool track : {false, true}) expectBetweenLines(Sheet::panel(height, rows, track));
    }
  }
}

TEST(ReaderSheet, FindsTheLastWholeLineAboveIt) {
  EXPECT_EQ(Sheet::underALine(309, 71, 34), 309);
  EXPECT_EQ(Sheet::underALine(309, 69, 28), 293);
  EXPECT_EQ(Sheet::underALine(60, 71, 34), 0);
  EXPECT_EQ(Sheet::underALine(309, 71, 0), 0);
}

TEST(ReaderSheet, HasRoomForItsHeading) {
  EXPECT_LE(Sheet::toolbar(UPRIGHT, false).top + 50, Sheet::toolbar(UPRIGHT, false).words);
  EXPECT_LE(Sheet::toolbar(UPRIGHT, true).top + 50, Sheet::toolbar(UPRIGHT, true).heading);
  EXPECT_LE(Sheet::panel(ON_ITS_SIDE, 100, true).top + 38, Sheet::panel(ON_ITS_SIDE, 100, true).heading);
}

TEST(ReaderSheet, LeavesSomeOfThePageToTouch) {
  for (const int height : {UPRIGHT, ON_ITS_SIDE}) EXPECT_GE(Sheet::panel(height, 100, false).top, 64);
}

TEST(ReaderSheet, ShowsAShortListWhole) {
  EXPECT_EQ(Sheet::panel(UPRIGHT, 3, false).rowCount, 3);
  EXPECT_EQ(Sheet::panel(UPRIGHT, 4, true).rowCount, 4);
  EXPECT_EQ(Sheet::panel(UPRIGHT, 4, true).pages(4), 1);
}

TEST(ReaderSheet, CountsThePagesOfALongList) {
  const Sheet sheet = Sheet::panel(UPRIGHT, 61, false);
  EXPECT_EQ(sheet.pages(61), (61 + sheet.rowCount - 1) / sheet.rowCount);
  EXPECT_EQ(sheet.pages(0), 1);
}

TEST(ReaderSheet, RowsEndAboveTheTiles) {
  const Sheet sheet = Sheet::panel(ON_ITS_SIDE, 9, true);
  EXPECT_LT(sheet.rows + sheet.rowCount * Sheet::ROW_HEIGHT, sheet.tiles);
}
}  // namespace
