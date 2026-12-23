#include <gtest/gtest.h>

#include "lamplight/Finish.h"

using lamplight::FinishLayout;
using lamplight::newestPassages;
using Indices = std::vector<size_t>;

namespace {

Indices newest(const std::vector<uint32_t>& times, const size_t most = 2) {
  return newestPassages(times.size(), most, [&times](const size_t i) { return times[i]; });
}

TEST(Finish, ShowsThePassagesThatWereKeptLast) {
  EXPECT_EQ(newest({}), Indices{});
  EXPECT_EQ(newest({10}), Indices{0});
  EXPECT_EQ(newest({10, 20, 30, 40}), (Indices{3, 2}));
  // Sync puts passages from another reader at the end, whatever their time.
  EXPECT_EQ(newest({10, 40, 30, 20}), (Indices{1, 2}));
}

TEST(Finish, OrdersPassagesOfTheSameTimeByTheirPlace) { EXPECT_EQ(newest({10, 10, 10}), (Indices{2, 1})); }

TEST(Finish, TakesAPassageWithoutATimeForAsNewAsTheOneBefore) {
  EXPECT_EQ(newest({0, 0, 0}), (Indices{2, 1}));
  EXPECT_EQ(newest({10, 20, 0}), (Indices{2, 1}));
  EXPECT_EQ(newest({10, 20, 0, 30}), (Indices{3, 2}));
}

TEST(Finish, KeepsThePixelsOfTheDesignWhenEveryPartIsThere) { EXPECT_EQ(FinishLayout::shift(474, true), 0); }

TEST(Finish, CentersTheRestWhenAPartIsMissing) {
  for (const bool hasNext : {true, false}) {
    for (const int keptBottom : {0, 304, 474}) {
      const int shift = FinishLayout::shift(keptBottom, hasNext);
      if (keptBottom > 0 && hasNext) continue;
      const int above = FinishLayout::HEAD_TOP + shift - FinishLayout::RULE;
      const int bottom = (keptBottom > 0 ? keptBottom : FinishLayout::HEAD_BOTTOM) + shift;
      const int below = (hasNext ? FinishLayout::NEXT_TOP : FinishLayout::CLOSE_TOP) - bottom;
      EXPECT_LE(std::abs(above - below), 1) << keptBottom << " " << hasNext;
      EXPECT_GT(above, 0);
    }
  }
}

}  // namespace
