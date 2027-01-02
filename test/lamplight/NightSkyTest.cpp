#include <gtest/gtest.h>

#include <algorithm>
#include <string>

#include "lamplight/NightSky.h"

using namespace lamplight;

TEST(NightSky, TheMoonIsTheRealOne) {
  // Days since 1970: 30 June 2026 began with a full moon, and 15 June 2026 had a new one.
  EXPECT_NEAR(moonPhase(20634), 0.5f, 0.04f);
  const float fresh = moonPhase(20619);
  EXPECT_LT(std::min(fresh, 1 - fresh), 0.04f);
}

TEST(NightSky, TheMoonGrowsFromTheRight) {
  EXPECT_TRUE(isMoonLit(0.25f, 5, 0, 18));
  EXPECT_FALSE(isMoonLit(0.25f, -5, 0, 18));
  EXPECT_FALSE(isMoonLit(0.75f, 5, 0, 18));
  EXPECT_TRUE(isMoonLit(0.75f, -5, 0, 18));
  for (const int x : {-17, 0, 17}) {
    EXPECT_TRUE(isMoonLit(0.5f, x, 0, 18));
    EXPECT_FALSE(isMoonLit(0.0f, x, 0, 18));
  }
}

TEST(NightSky, TheLightGetsWeakerWithTheDistance) {
  EXPECT_TRUE(Glow::isLit(0, 0));
  EXPECT_TRUE(Glow::isLit(Glow::WHOLE, 0));
  EXPECT_FALSE(Glow::isLit(Glow::ENDS, 0));
  const auto lit = [](const int from, const int to) {
    int count = 0;
    for (int y = -20; y < 20; ++y) {
      for (int x = from; x < to; ++x) count += Glow::isLit(x, y);
    }
    return count;
  };
  EXPECT_GT(lit(108, 118), lit(124, 134));
  EXPECT_GT(lit(124, 134), lit(140, 150));
}

TEST(NightSky, APieceKeepsItsStars) {
  const auto stars = [](const char* title) {
    SkyDice dice(title);
    return constellation(dice, 280, 44);
  };
  const auto one = stars("Salt");
  const auto again = stars("Salt");
  const auto other = stars("Tunnels");
  bool same = true;
  for (size_t i = 0; i < one.size(); ++i) {
    EXPECT_EQ(one[i].x, again[i].x);
    EXPECT_EQ(one[i].y, again[i].y);
    same &= one[i].x == other[i].x && one[i].y == other[i].y;
    if (i > 0) EXPECT_GT(one[i].x, one[i - 1].x);
  }
  EXPECT_FALSE(same);
}

TEST(NightSky, EveryConstellationStaysInItsField) {
  for (int n = 0; n < 500; ++n) {
    SkyDice dice(std::to_string(n));
    for (const SkyPoint star : constellation(dice, 280, 44)) {
      EXPECT_TRUE(star.x >= 0 && star.x <= 280 && star.y >= 0 && star.y <= 44);
    }
  }
}
