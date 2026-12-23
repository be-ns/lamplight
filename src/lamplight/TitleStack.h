#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "TitleLines.h"

// A title as a cover: capitals in lines of different sizes, important words large and the
// words that lean on them small. The same stack as on the first page of a piece, which
// tools/press/opener.py makes. Without hardware.
namespace lamplight {

struct StackLine {
  std::string text;
  int points;
};

struct TitleStack {
  std::vector<StackLine> lines;
  int gap = 30;       // px, from the foot of a line to the capitals of the next
  bool whole = true;  // false when the end is missing; the last line then needs an ellipsis

  static constexpr int capHeight(const int points) { return points * 4 / 3; }
  int height() const {
    int sum = 0;
    for (const StackLine& line : lines) sum += capHeight(line.points) + gap;
    return lines.empty() ? 0 : sum - gap;
  }
};

namespace stack {
inline constexpr int SMALL = 15;
inline constexpr int LARGE[] = {46, 28, 22, 18, SMALL};
inline constexpr int EVEN[] = {28, 22, 18};
inline constexpr int MIDDLE = EVEN[0];

inline std::string_view bare(std::string_view word) {
  static constexpr std::string_view MARKS = ".,:;!?'\"()";
  const size_t from = word.find_first_not_of(MARKS);
  return from == std::string_view::npos ? word : word.substr(from, word.find_last_not_of(MARKS) + 1 - from);
}

// The words, with one that is wider than a line in parts. Such a word is mostly a line of a
// script that has no spaces.
template <typename Measure>
std::string cut(const std::string_view title, const int points, const int width, Measure& measure) {
  std::string result;
  for (const std::string_view word : wordsOf(title)) {
    if (!result.empty()) result += ' ';
    if (measure(std::string(word), points) <= width) {
      result += word;
      continue;
    }
    // One in letters, which is rare at this length, gets a hyphen.
    const int hyphen = static_cast<unsigned char>(word.front()) < 0x80 ? measure("-", points) : 0;
    std::string part;
    for (size_t at = 0; at < word.size();) {
      size_t end = at + 1;
      while (end < word.size() && (word[end] & 0xC0) == 0x80) ++end;
      const std::string longer = part + std::string(word.substr(at, end - at));
      if (!part.empty() && measure(longer, points) > width - hyphen) {
        result += part + (hyphen > 0 ? "- " : " ");
        part.clear();
        continue;
      }
      part = longer;
      at = end;
    }
    result += part;
  }
  return result;
}
}  // namespace stack

// `title` is in capitals where its script has them. `measure(const std::string&, int points)`
// gives the width of a line.
template <typename Measure>
TitleStack stackTitle(const std::string_view title, const int width, const int room, Measure&& measure) {
  const std::vector<std::string_view> words = wordsOf(title);
  bool anyLarge = false;
  for (const auto& word : words) anyLarge |= !leansOnNext(stack::bare(word));

  // The largest size up to `most` in which a word fits on a line. 0 when there is none.
  const auto largest = [&](const std::string& text, const int most) {
    for (const int points : stack::LARGE) {
      if (points <= most && measure(text, points) <= width) return points;
    }
    return 0;
  };

  struct Try {
    int size;
    int gap;
  };
  for (const auto [size, gap] :
       {Try{stack::LARGE[0], 30}, Try{stack::LARGE[0], 22}, Try{stack::MIDDLE, 30}, Try{stack::MIDDLE, 22}}) {
    TitleStack result;
    result.gap = gap;
    bool fits = true;
    for (const auto& word : words) {
      const std::string text(word);
      const bool small = anyLarge && leansOnNext(stack::bare(word));
      if (!result.lines.empty() && result.lines.back().points == (small ? stack::SMALL : size)) {
        const std::string longer = result.lines.back().text + " " + text;
        if (measure(longer, result.lines.back().points) <= width) {
          result.lines.back().text = longer;
          continue;
        }
      }
      const int points = small ? stack::SMALL : largest(text, size);
      fits &= points > 0;
      result.lines.push_back({text, points});
    }
    if (fits && result.height() <= room) return result;
  }

  // Too long for that. Lines of one size stay readable from further away than a stack in small
  // letters. A word is cut only when it is too wide in every size.
  TitleStack result;
  for (const bool cutting : {false, true}) {
    for (const int points : stack::EVEN) {
      const std::string text = cutting ? stack::cut(title, points, width, measure) : std::string(title);
      result = {};
      result.gap = points < stack::MIDDLE ? 20 : 30;
      const int step = TitleStack::capHeight(points) + result.gap;
      const auto broken = breakTitle(text, width, static_cast<size_t>(std::max(1, (room + result.gap) / step)),
                                     [&](const std::string& line) { return measure(line, points); });
      result.whole = broken.whole;
      bool fits = broken.whole;
      for (const std::string& line : broken.lines) {
        fits &= measure(line, points) <= width;
        result.lines.push_back({line, points});
      }
      if (fits) return result;
    }
  }
  result.whole = false;
  return result;
}

}  // namespace lamplight
