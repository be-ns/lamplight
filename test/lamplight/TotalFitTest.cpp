#include <Epub/Epub/TotalFit.h>
#include <gtest/gtest.h>

#include <random>

using totalfit::Break;

namespace {
constexpr int SPACE = 7;
constexpr totalfit::Give GIVE = totalfit::justified(SPACE);

// Words of the given widths; every third pixel column of a wide word can take a hyphen.
std::vector<Break> paragraph(const std::vector<int>& words, const bool hyphens) {
  std::vector<Break> out{{0, 0, 0, 0, 0, 0, 0, 0, false, false}};
  int x = 0;
  for (size_t i = 0; i < words.size(); ++i) {
    const auto gaps = static_cast<uint16_t>(i);
    if (i > 0) {
      out.push_back(
          {static_cast<uint16_t>(i), 0, x, x + SPACE, static_cast<uint16_t>(i - 1), gaps, 0, 0, false, false});
      x += SPACE;
    }
    if (hyphens && words[i] >= 60) {
      for (int cut = 24; cut + 30 <= words[i]; cut += 24) {
        out.push_back(
            {static_cast<uint16_t>(i), static_cast<uint16_t>(cut), x + cut + 8, x + cut, gaps, gaps, 0, 0, true, true});
      }
    }
    x += words[i];
  }
  const auto n = static_cast<uint16_t>(words.size());
  out.push_back({n, 0, x, x, static_cast<uint16_t>(n - 1), static_cast<uint16_t>(n - 1), 0, 0, false, false});
  return out;
}

// The rules once more, written the plain way.
totalfit::Cost total(const std::vector<Break>& breaks, const std::vector<uint16_t>& chosen,
                     const totalfit::Column& column) {
  totalfit::Cost sum = 0;
  size_t from = 0;
  int run = 0;
  int line = 0;
  for (const uint16_t b : chosen) {
    const bool last = b + 1u == breaks.size();
    const int width = line == 0 ? column.first : line < column.capLines ? column.capWidth : column.width;
    if (breaks[b].end <= breaks[from].start) return totalfit::IMPOSSIBLE;
    const auto cost = totalfit::lineCost(breaks[b].end - breaks[from].start, width,
                                         breaks[b].gapsEnd - breaks[from].gapsStart, GIVE, breaks[b].hyphen, last);
    if (cost >= totalfit::IMPOSSIBLE) return cost;
    sum += cost;
    run = breaks[b].hyphen ? run + 1 : 0;
    if (run > 2) return totalfit::IMPOSSIBLE;
    if (run == 2) sum += totalfit::DOUBLE_HYPHEN_COST;
    if (last && breaks[from].offset && breaks[from].word + 1 == breaks[b].word)
      sum += totalfit::SPLIT_WORD_LAST_LINE_COST;
    from = b;
    ++line;
  }
  return sum;
}

std::vector<int> randomWords(std::mt19937& random, const size_t count) {
  std::uniform_int_distribution<int> width(8, 130);
  std::vector<int> words(count);
  for (int& w : words) w = width(random);
  return words;
}
}  // namespace

TEST(TotalFit, OneShortLineIsLeftAlone) {
  const auto breaks = paragraph({40, 40, 40}, false);
  EXPECT_EQ(totalfit::choose(breaks, {424, 424}, GIVE), (std::vector<uint16_t>{3}));
}

TEST(TotalFit, WordWiderThanTheLineGivesUp) {
  EXPECT_TRUE(totalfit::choose(paragraph({40, 500, 40}, false), {424, 424}, GIVE).empty());
}

// Against every possible set of breaks, for short random paragraphs, some beside a drop cap.
TEST(TotalFit, MatchesExhaustiveSearch) {
  std::mt19937 random(1);
  int set = 0;
  for (int round = 0; round < 600; ++round) {
    const auto breaks = paragraph(randomWords(random, 7), true);
    totalfit::Column column{200, 200};
    if (round % 2) column = {150, 200, 1 + round % 3, 150};
    ASSERT_LT(breaks.size(), 42u);
    totalfit::Cost best = totalfit::IMPOSSIBLE;
    std::vector<uint16_t> path;
    const auto walk = [&](const auto& self, const size_t from) -> void {
      for (size_t b = from + 1; b < breaks.size(); ++b) {
        path.push_back(static_cast<uint16_t>(b));
        if (total(breaks, path, column) < totalfit::IMPOSSIBLE) {
          if (b + 1 == breaks.size()) {
            best = std::min(best, total(breaks, path, column));
          } else {
            self(self, b);
          }
        }
        path.pop_back();
      }
    };
    walk(walk, 0);
    const auto chosen = totalfit::choose(breaks, column, GIVE);
    if (best >= totalfit::IMPOSSIBLE) {
      EXPECT_TRUE(chosen.empty());
    } else {
      ASSERT_FALSE(chosen.empty());
      EXPECT_EQ(total(breaks, chosen, column), best) << "round " << round;
      ++set;
    }
  }
  EXPECT_GT(set, 300);
}

TEST(TotalFit, LongParagraphsKeepTheRules) {
  std::mt19937 random(2);
  for (int round = 0; round < 200; ++round) {
    const auto breaks = paragraph(randomWords(random, 300), true);
    const auto chosen = totalfit::choose(breaks, {396, 424}, GIVE);
    ASSERT_FALSE(chosen.empty());
    EXPECT_EQ(chosen.back() + 1u, breaks.size());
    size_t from = 0;
    int run = 0;
    for (const uint16_t b : chosen) {
      const int gaps = breaks[b].gapsEnd - breaks[from].gapsStart;
      const int natural = breaks[b].end - breaks[from].start;
      EXPECT_LE(natural - (from == 0 ? 396 : 424), gaps * GIVE.shrink + 0.001f);
      run = breaks[b].hyphen ? run + 1 : 0;
      EXPECT_LE(run, 2);
      from = b;
    }
  }
}

TEST(TotalFit, AGapGivesUpWholePixelsDownToNineTenths) {
  EXPECT_EQ(totalfit::tightGap(5), 5);  // 4.5 is not a pixel; 4 would be too narrow
  EXPECT_EQ(totalfit::tightGap(6), 5);
  EXPECT_EQ(totalfit::tightGap(7), 6);
  EXPECT_EQ(totalfit::tightGap(8), 7);
  EXPECT_EQ(totalfit::tightGap(10), 9);
  for (int gap = 1; gap < 40; ++gap) {
    EXPECT_LE(totalfit::tightGap(gap), gap);
    EXPECT_GE(totalfit::tightGap(gap) * 10 + 5, gap * 9) << gap;
  }
}

TEST(TotalFit, OnlyTheGapsThatMayShrinkTakeUpALongLine) {
  const totalfit::Give give{3.5f, 1.0f, 0.0f, false};
  // Three pixels too long, with four gaps.
  EXPECT_LT(totalfit::lineCost(427, 424, 4, give, false, false), totalfit::IMPOSSIBLE);
  EXPECT_LT(totalfit::lineCost(427, 424, 4, give, false, false, 1), totalfit::IMPOSSIBLE);
  EXPECT_EQ(totalfit::lineCost(427, 424, 4, give, false, false, 2), totalfit::IMPOSSIBLE);
  // The fewer gaps share the squeeze, the worse the line.
  EXPECT_GT(totalfit::lineCost(427, 424, 4, give, false, false, 1),
            totalfit::lineCost(427, 424, 4, give, false, false));
  // Nothing changes for a line that fits.
  EXPECT_EQ(totalfit::lineCost(420, 424, 4, give, false, false, 4),
            totalfit::lineCost(420, 424, 4, give, false, false));
  // A line with no gap that can shrink must fit as it is.
  EXPECT_EQ(totalfit::lineCost(425, 424, 2, give, false, false, 2), totalfit::IMPOSSIBLE);
  EXPECT_LT(totalfit::lineCost(424, 424, 2, give, false, false, 2), totalfit::IMPOSSIBLE);
}

// Two ways to set three words of 140 px and one of 20: all four on a line that is two pixels too
// long, or the last word alone below.
TEST(TotalFit, ALineIsNotSqueezedAtGapsThatMustKeepTheirWidth) {
  const totalfit::Give give{3.5f, 1.0f, 0.0f, false};
  const auto breaks = [](const int16_t rigid) {
    std::vector<totalfit::Break> list;
    list.push_back({0, 0, 0, 0, 0, 0, 0, 0, false, false});
    list.push_back({3, 0, 434, 441, 2, 3, 0, 0, false, false, false, 0, rigid});
    list.push_back({4, 0, 461, 461, 3, 3, 0, 0, false, false, false, 0, rigid});
    return list;
  };
  EXPECT_EQ(totalfit::choose(breaks(0), {459, 459}, give), (std::vector<uint16_t>{2}));
  EXPECT_EQ(totalfit::choose(breaks(1), {459, 459}, give), (std::vector<uint16_t>{2}));
  EXPECT_EQ(totalfit::choose(breaks(2), {459, 459}, give), (std::vector<uint16_t>{1, 2}));
}
