#include <gtest/gtest.h>

#include <set>
#include <string>

#include "src/lamplight/Marginalia.h"

using lamplight::marginalFor;

TEST(Marginalia, TheTitleDecidesOnceAndForAll) {
  // These places are on the reader's pages: another hash would move every drawing.
  EXPECT_EQ(marginalFor("Salt", 8).drawing, marginalFor("Salt", 8).drawing);
  static_assert(marginalFor("Salt", 8).place == marginalFor("Salt", 8).place);
  EXPECT_NE(marginalFor("Salt", 8).place, marginalFor("Iron gates", 8).place);
}

TEST(Marginalia, NeverNearTheStartOrTheEnd) {
  std::set<int> drawings;
  std::set<int> tenths;
  for (int i = 0; i < 500; ++i) {
    const auto marginal = marginalFor("Piece " + std::to_string(i), 8);
    EXPECT_GE(marginal.place, 0.15f);
    EXPECT_LT(marginal.place, 0.85f);
    ASSERT_LT(marginal.drawing, 8);
    drawings.insert(marginal.drawing);
    tenths.insert(static_cast<int>(marginal.place * 10));
  }
  EXPECT_EQ(drawings.size(), 8u);
  EXPECT_EQ(tenths.size(), 8u);
}

TEST(Marginalia, APieceWithoutATitleHasAPlaceToo) { EXPECT_GE(marginalFor("", 8).place, 0.15f); }

// A joiner or a direction mark is in the bytes of a title, but the reader never sees it.
TEST(Marginalia, AMarkThatDrawsNothingDoesNotChangeThePage) {
  const auto plain = marginalFor("One lamp, two lamps", 8);
  for (const char* mark : {"\u2060", "\u200e", "\u200d", "\ufeff"}) {
    const auto marked = marginalFor(std::string("One") + mark + " lamp, two lamps", 8);
    EXPECT_EQ(marked.place, plain.place);
    EXPECT_EQ(marked.drawing, plain.drawing);
  }
}
