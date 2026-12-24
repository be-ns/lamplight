#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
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
  int8_t hangRight;    // how far the last character may stand in the right margin
  int8_t hangLeft;     // the same for the next line's first character
  bool hyphen;         // the line shows a hyphen at its end
  bool addsHyphen;     // ...that is not in the text
  bool tears = false;  // splits a word without a hyphen, where nothing else is possible
  // Of the gaps before `end`, those that must keep their width when a line is squeezed. Before
  // `start` there are rigidEnd + rigidStep of them.
  int8_t rigidStep = 0;
  int16_t rigidEnd = 0;
};
static_assert(sizeof(Break) <= 24, "a paragraph has two of these a word");

// How far a line may give before it looks wrong (r = 1).
struct Give {
  float stretch;  // pixels per gap
  float shrink;
  float ragged;  // pixels a line may simply fall short, for ragged right
  bool lastToo;  // the last line counts like the others, for centered text
};
constexpr Give justified(const float space) { return {space * 0.5f, space * 0.1f, 0.0f, false}; }
// On a screen a gap gives up whole pixels: this is nine tenths of it, to the nearest pixel.
constexpr int tightGap(const int gap) { return (gap * 9 + 5) / 10; }
constexpr Give raggedRight(const float em) { return {0.0f, 0.0f, em * 2.0f, false}; }
constexpr Give centered(const float em) { return {0.0f, 0.0f, em * 2.0f, true}; }

// Costs are whole numbers, so that one bad line can't round away the lines after it.
using Cost = int64_t;
constexpr Cost IMPOSSIBLE = INT64_MAX / 4;
constexpr float HYPHEN_PENALTY = 50.0f;
constexpr float HOPELESS = 1e5f;  // reached at r = 10; from there a line's cost grows slowly
constexpr Cost DOUBLE_HYPHEN_COST = Cost{3000} * 3000;
constexpr Cost SPLIT_WORD_LAST_LINE_COST = 1'000'000'000'000;
constexpr Cost TORN_WORD_COST = SPLIT_WORD_LAST_LINE_COST;
constexpr int MAX_HYPHENS_IN_A_ROW = 2;

inline Cost lineCost(const int natural, const int width, const int gaps, const Give& give, const bool hyphen,
                     const bool lastLine, const int rigid = 0) {
  const int spare = width - natural;
  float r = 0;
  if (spare < 0) {
    const float shrink = static_cast<float>(gaps - rigid) * give.shrink;
    if (static_cast<float>(-spare) > shrink) return IMPOSSIBLE;
    r = static_cast<float>(-spare) / shrink;
  } else if (!lastLine || give.lastToo) {
    // A line of one word can't stretch: price it as if it had a sliver of a gap.
    r = static_cast<float>(spare) / (std::max(static_cast<float>(gaps), 0.25f) * give.stretch + give.ragged);
  }
  float badness = 100.0f * r * r * r;
  if (badness > HOPELESS) badness = HOPELESS + 1000.0f * (r - 10.0f);
  const float base = 1.0f + badness + (hyphen ? HYPHEN_PENALTY : 0.0f);
  return static_cast<Cost>(base * base);
}

struct Column {
  int first;         // width of the first line, after its indent
  int width;         // of every line that follows...
  int capLines = 0;  // ...but the first capLines stand beside a drop cap
  int capWidth = 0;
};

// breaks[0] is the paragraph's start and breaks.back() its end. hyphensBefore
// counts the hyphenated lines just above, when the paragraph is set in parts.
// Returns the indices of the chosen breaks after the start, or nothing when some
// line can't be set, and the caller should use its ordinary breaker.
inline std::vector<uint16_t> choose(const std::vector<Break>& breaks, const Column& column, const Give& give,
                                    const int hyphensBefore = 0) {
  constexpr uint16_t NONE = UINT16_MAX;
  constexpr int RUNS = MAX_HYPHENS_IN_A_ROW + 1;
  // The best way to end a line at one break, by hyphenated lines in a row ending here.
  struct Node {
    Cost cost[RUNS] = {IMPOSSIBLE, IMPOSSIBLE, IMPOSSIBLE};
    uint16_t from[RUNS] = {NONE, NONE, NONE};  // previous break
    uint8_t fromState[RUNS] = {};              // its layer * RUNS + run
  };
  const size_t count = breaks.size();
  if (count < 2 || count >= NONE || column.capLines > 20) return {};
  // Beside a drop cap the width depends on the line, so every break has a node for each line
  // number up to capLines. The last of them stands for all lines below the cap.
  const size_t layers = column.capLines + 1;
  const std::unique_ptr<Node[]> nodes(new (std::nothrow) Node[count * layers]);
  if (!nodes) return {};
  nodes[0].cost[std::clamp(hyphensBefore, 0, MAX_HYPHENS_IN_A_ROW)] = 0;

  // A last line that starts in or after this word, at a hyphen, is only a part of a word.
  uint16_t lastWord = 0;
  for (size_t b = count - 1; b-- > 1;) {
    if (breaks[b].offset != 0) continue;
    lastWord = breaks[b].word;
    break;
  }

  const int widest = std::max({column.first, column.width, column.capLines > 0 ? column.capWidth : 0});
  size_t oldest = 0;  // breaks before this one are too far back for any later line
  for (size_t b = 1; b < count; ++b) {
    const Break& to = breaks[b];
    const bool lastLine = b + 1 == count;
    for (size_t a = oldest; a < b; ++a) {
      const Break& from = breaks[a];
      if (to.end <= from.start || (to.offset != 0 && to.offset == from.offset && to.word == from.word)) continue;
      const int gaps = to.gapsEnd - from.gapsStart;
      const int rigid = std::clamp(to.rigidEnd - from.rigidEnd - from.rigidStep, 0, gaps);
      const int natural = to.end - from.start - to.hangRight - from.hangLeft;
      // Every later line from here is longer still. The slack covers hyphens and hanging marks.
      if (a == oldest && natural > widest + widest / 2) {
        ++oldest;
        continue;
      }
      const bool halfWord = lastLine && from.offset != 0 && from.word >= lastWord;
      for (size_t layer = 0; layer < layers; ++layer) {
        const Node& start = nodes[a * layers + layer];
        if (std::min({start.cost[0], start.cost[1], start.cost[2]}) >= IMPOSSIBLE) continue;
        const int lineWidth = a == 0 ? column.first : layer + 1 < layers ? column.capWidth : column.width;
        Cost cost = lineCost(natural, lineWidth, gaps, give, to.hyphen, lastLine, rigid);
        if (cost >= IMPOSSIBLE) continue;
        if (halfWord) cost += SPLIT_WORD_LAST_LINE_COST;
        if (to.tears) cost += TORN_WORD_COST;
        Node& finish = nodes[b * layers + std::min(layer + 1, layers - 1)];
        for (int run = 0; run < RUNS; ++run) {
          const int newRun = to.hyphen ? run + 1 : 0;
          if (start.cost[run] >= IMPOSSIBLE || newRun >= RUNS) continue;
          const Cost total = start.cost[run] + cost + (newRun == 2 ? DOUBLE_HYPHEN_COST : 0);
          if (total < finish.cost[newRun]) {
            finish.cost[newRun] = total;
            finish.from[newRun] = static_cast<uint16_t>(a);
            finish.fromState[newRun] = static_cast<uint8_t>(layer * RUNS + run);
          }
        }
      }
    }
  }

  size_t layer = 0;
  int run = 0;
  Cost best = IMPOSSIBLE;
  for (size_t l = 0; l < layers; ++l) {
    for (int r = 0; r < RUNS; ++r) {
      const Cost cost = nodes[(count - 1) * layers + l].cost[r];
      if (cost >= best) continue;
      best = cost;
      layer = l;
      run = r;
    }
  }
  if (best >= IMPOSSIBLE) return {};
  std::vector<uint16_t> chosen;
  for (size_t at = count - 1; at != 0;) {
    chosen.push_back(static_cast<uint16_t>(at));
    const Node& node = nodes[at * layers + layer];
    at = node.from[run];
    const uint8_t state = node.fromState[run];
    layer = state / RUNS;
    run = state % RUNS;
  }
  std::reverse(chosen.begin(), chosen.end());
  return chosen;
}

}  // namespace totalfit
