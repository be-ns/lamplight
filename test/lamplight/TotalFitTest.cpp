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

float total(const std::vector<Break>& breaks, const std::vector<uint16_t>& chosen, const int width) {
  float sum = 0;
  size_t from = 0;
  int run = 0;
  for (const uint16_t b : chosen) {
    const bool last = b + 1u == breaks.size();
    sum += totalfit::lineCost(breaks[b].end - breaks[from].start, width, breaks[b].gapsEnd - breaks[from].gapsStart,
                              GIVE, breaks[b].hyphen, last);
    run = breaks[b].hyphen ? run + 1 : 0;
    if (run > 2) return INFINITY;
    if (run == 2) sum += totalfit::DOUBLE_HYPHEN_COST;
    if (last && breaks[from].offset && breaks[from].word + 1 == breaks[b].word)
      sum += totalfit::SPLIT_WORD_LAST_LINE_COST;
    from = b;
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
  EXPECT_EQ(totalfit::choose(breaks, 424, 424, GIVE), (std::vector<uint16_t>{3}));
}

TEST(TotalFit, WordWiderThanTheLineGivesUp) {
  EXPECT_TRUE(totalfit::choose(paragraph({40, 500, 40}, false), 424, 424, GIVE).empty());
}

// Against every possible set of breaks, for short random paragraphs.
TEST(TotalFit, MatchesExhaustiveSearch) {
  std::mt19937 random(1);
  for (int round = 0; round < 300; ++round) {
    const auto breaks = paragraph(randomWords(random, 6), true);
    const int width = 200;
    const size_t inner = breaks.size() - 2;
    ASSERT_LT(inner, 40u);
    float best = INFINITY;
    std::vector<uint16_t> path;
    const auto walk = [&](const auto& self, const size_t from) -> void {
      for (size_t b = from + 1; b < breaks.size(); ++b) {
        const float cost =
            totalfit::lineCost(breaks[b].end - breaks[from].start, width, breaks[b].gapsEnd - breaks[from].gapsStart,
                               GIVE, breaks[b].hyphen, b + 1 == breaks.size());
        if (breaks[b].end <= breaks[from].start || std::isinf(cost)) continue;
        path.push_back(static_cast<uint16_t>(b));
        if (b + 1 == breaks.size()) {
          best = std::min(best, total(breaks, path, width));
        } else {
          self(self, b);
        }
        path.pop_back();
      }
    };
    walk(walk, 0);
    const auto chosen = totalfit::choose(breaks, width, width, GIVE);
    if (std::isinf(best)) {
      EXPECT_TRUE(chosen.empty());
    } else {
      ASSERT_FALSE(chosen.empty());
      EXPECT_LE(total(breaks, chosen, width), best * 1.0001f) << "round " << round;
    }
  }
}

TEST(TotalFit, LongParagraphsKeepTheRules) {
  std::mt19937 random(2);
  for (int round = 0; round < 200; ++round) {
    const auto breaks = paragraph(randomWords(random, 300), true);
    const auto chosen = totalfit::choose(breaks, 396, 424, GIVE);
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
