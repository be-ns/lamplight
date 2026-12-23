#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

// Knuth-Plass line breaking: picks the breaks that make the whole paragraph
// even, instead of filling one line at a time. No text or fonts in here; the
// caller measures. docs/lamplight/spec.md, "Line breaking".
namespace totalfit {

// One place a line may end. Positions run along the unbroken paragraph.
struct Break {
  uint16_t word;     // the next line starts in this word...
  uint16_t offset;   // ...at this byte; 0 = at its start
  int32_t end;       // where a line ending here stops, any added hyphen included
  int32_t start;     // where a line starting here begins
  uint16_t gapsEnd;  // stretchable gaps before `end`, and before `start`
  uint16_t gapsStart;
  int8_t hangRight;  // how far the last character may stand in the right margin
  int8_t hangLeft;   // the same for the next line's first character
  bool hyphen;       // the line shows a hyphen at its end
  bool addsHyphen;   // ...that is not in the text
};

// How far a line may give before it looks wrong (r = 1).
struct Give {
  float stretch;  // pixels per gap
  float shrink;
  float ragged;  // pixels a line may simply fall short, for ragged right
};
constexpr Give justified(const float space) { return {space * 0.5f, space * 0.1f, 0.0f}; }
constexpr Give raggedRight(const float em) { return {0.0f, 0.0f, em * 2.0f}; }

constexpr float HYPHEN_PENALTY = 50.0f;
constexpr float DOUBLE_HYPHEN_COST = 3000.0f * 3000.0f;
constexpr float SPLIT_WORD_LAST_LINE_COST = 1e12f;
constexpr int MAX_HYPHENS_IN_A_ROW = 2;

inline float lineCost(const int natural, const int width, const int gaps, const Give& give, const bool hyphen,
                      const bool lastLine) {
  const int spare = width - natural;
  float r = 0;
  if (spare < 0) {
    const float shrink = static_cast<float>(gaps) * give.shrink;
    if (static_cast<float>(-spare) > shrink) return std::numeric_limits<float>::infinity();
    r = static_cast<float>(spare) / shrink;
  } else if (!lastLine) {
    // A line of one word can't stretch: price it as if it had a sliver of a gap.
    r = static_cast<float>(spare) / (std::max(static_cast<float>(gaps), 0.25f) * give.stretch + give.ragged);
  }
  const float base = 1.0f + 100.0f * std::fabs(r * r * r) + (hyphen ? HYPHEN_PENALTY : 0.0f);
  return base * base;
}

// breaks[0] is the paragraph's start and breaks.back() its end. hyphensBefore
// counts the hyphenated lines just above, when the paragraph is set in parts.
// Returns the indices of the chosen breaks after the start, or nothing when some
// line can't be set, and the caller should use its ordinary breaker.
inline std::vector<uint16_t> choose(const std::vector<Break>& breaks, const int firstWidth, const int width,
                                    const Give& give, const int hyphensBefore = 0) {
  constexpr float INF = std::numeric_limits<float>::infinity();
  constexpr uint16_t NONE = UINT16_MAX;
  constexpr int RUNS = MAX_HYPHENS_IN_A_ROW + 1;
  struct Node {
    float cost[RUNS];     // by hyphenated lines in a row ending here
    uint16_t from[RUNS];  // previous break
    uint8_t fromRun[RUNS];
  };
  const size_t count = breaks.size();
  if (count < 2 || count >= NONE) return {};
  std::vector<Node> nodes(count, Node{{INF, INF, INF}, {NONE, NONE, NONE}, {0, 0, 0}});
  nodes[0].cost[std::clamp(hyphensBefore, 0, MAX_HYPHENS_IN_A_ROW)] = 0;
  const uint16_t lastWord = breaks.back().word;

  size_t oldest = 0;  // breaks before this one are too far back for any later line
  for (size_t b = 1; b < count; ++b) {
    const Break& to = breaks[b];
    const bool lastLine = b + 1 == count;
    for (size_t a = oldest; a < b; ++a) {
      const Break& from = breaks[a];
      if (to.end <= from.start) continue;
      const int gaps = to.gapsEnd - from.gapsStart;
      const int natural = to.end - from.start - to.hangRight - from.hangLeft;
      const int lineWidth = a == 0 ? firstWidth : width;
      float cost = lineCost(natural, lineWidth, gaps, give, to.hyphen, lastLine);
      if (std::isinf(cost)) {
        // Every later line from here is longer still. The slack covers hyphens and hanging marks.
        if (a == oldest && natural > lineWidth + lineWidth / 2) ++oldest;
        continue;
      }
      if (lastLine && from.offset != 0 && from.word + 1 == lastWord) cost += SPLIT_WORD_LAST_LINE_COST;
      for (int run = 0; run < RUNS; ++run) {
        if (std::isinf(nodes[a].cost[run])) continue;
        const int newRun = to.hyphen ? run + 1 : 0;
        if (newRun >= RUNS) continue;
        const float total = nodes[a].cost[run] + cost + (newRun == 2 ? DOUBLE_HYPHEN_COST : 0.0f);
        if (total < nodes[b].cost[newRun]) {
          nodes[b].cost[newRun] = total;
          nodes[b].from[newRun] = static_cast<uint16_t>(a);
          nodes[b].fromRun[newRun] = static_cast<uint8_t>(run);
        }
      }
    }
  }

  const Node& end = nodes.back();
  int run = static_cast<int>(std::min_element(end.cost, end.cost + RUNS) - end.cost);
  if (std::isinf(end.cost[run])) return {};
  std::vector<uint16_t> chosen;
  for (size_t at = count - 1; at != 0;) {
    chosen.push_back(static_cast<uint16_t>(at));
    const uint16_t previous = nodes[at].from[run];
    run = nodes[at].fromRun[run];
    at = previous;
  }
  std::reverse(chosen.begin(), chosen.end());
  return chosen;
}

}  // namespace totalfit
