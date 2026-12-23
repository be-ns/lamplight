#pragma once

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

// How a title breaks into lines, without hardware.
namespace lamplight {

inline bool isOneOf(const std::string_view word, const std::string_view* first, const std::string_view* last) {
  std::string plain;
  for (const char c : word) plain += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
  return std::find(first, last, plain) != last;
}

// Words that lean on the next one: they never end a line, and are set small in a title stack.
inline bool leansOnNext(const std::string_view word) {
  static constexpr std::string_view SMALL[] = {
      "a",    "an",  "the",  "and",  "or",   "nor",  "but",    "if",      "so",    "as",  "at",
      "by",   "for", "from", "in",   "into", "is",   "it",     "its",     "of",    "off", "on",
      "onto", "our", "over", "per",  "than", "that", "their",  "to",      "under", "up",  "upon",
      "via",  "was", "we",   "were", "when", "with", "within", "without", "your",  "you", "are",
      "be",   "do",  "does", "did",  "has",  "have", "had",    "how",     "not"};
  return isOneOf(word, std::begin(SMALL), std::end(SMALL));
}

// Words that begin a new part of a title: a line reads well when it starts with one.
inline bool startsPart(const std::string_view word) {
  static constexpr std::string_view FIRST[] = {"and", "as", "at", "but",  "by",   "for", "from", "in",     "into",
                                               "of",  "on", "or", "than", "that", "to",  "with", "without"};
  return isOneOf(word, std::begin(FIRST), std::end(FIRST));
}

inline std::vector<std::string_view> wordsOf(const std::string_view text) {
  std::vector<std::string_view> words;
  size_t at = 0;
  while (at < text.size()) {
    const size_t start = text.find_first_not_of(" \t\r\n", at);
    if (start == std::string_view::npos) break;
    at = std::min(text.find_first_of(" \t\r\n", start), text.size());
    words.push_back(text.substr(start, at - start));
  }
  return words;
}

// Where the sentences of a text end, as sizes of its beginning. A full stop after an
// abbreviation or an initial ends none, and neither does one before a small letter.
inline std::vector<size_t> sentenceEnds(const std::string_view text) {
  static constexpr std::string_view SHORT[] = {"mr", "mrs", "ms", "dr",  "prof", "st", "sr",  "jr",
                                               "no", "vs",  "ca", "inc", "ltd",  "co", "gen", "sen"};
  static constexpr std::string_view CLOSING[] = {"\"", "'", ")", "]", "”", "“", "’", "»", "«"};
  std::vector<size_t> ends;
  const std::vector<std::string_view> words = wordsOf(text);
  for (size_t i = 0; i < words.size(); ++i) {
    std::string_view word = words[i];
    for (bool stripped = true; stripped;) {
      stripped = false;
      for (const std::string_view mark : CLOSING) {
        if (!word.ends_with(mark)) continue;
        word.remove_suffix(mark.size());
        stripped = true;
      }
    }
    if (i + 1 < words.size() && words[i + 1].front() >= 'a' && words[i + 1].front() <= 'z') continue;
    if (word.ends_with('.')) {
      word.remove_suffix(1);
      while (!word.empty() && (word.front() == '"' || word.front() == '(' || word.front() == '\''))
        word.remove_prefix(1);
      const bool initials = word.size() <= 1 || word.find('.') != std::string_view::npos;  // J. or U.S.
      if (initials || isOneOf(word, std::begin(SHORT), std::end(SHORT))) continue;
    } else if (!word.ends_with('!') && !word.ends_with('?')) {
      continue;
    }
    ends.push_back(static_cast<size_t>(words[i].data() + words[i].size() - text.data()));
  }
  return ends;
}

struct TitleLines {
  std::vector<std::string> lines;
  bool whole = true;  // false when the end is missing; the last line then needs an ellipsis
};

// The fewest lines that hold the text, as even as they can be. `measure(const std::string&)`
// gives the width of a line. A word wider than a line stands alone on one.
template <typename Measure>
TitleLines breakTitle(const std::string_view text, const int width, const size_t maxLines, Measure&& measure) {
  constexpr size_t MAX_WORDS = 60;
  std::vector<std::string_view> words = wordsOf(text);
  TitleLines title;
  if (words.empty() || maxLines == 0) return title;
  if (words.size() > MAX_WORDS) {
    words.resize(MAX_WORDS);
    title.whole = false;
  }
  const size_t n = words.size();
  const auto line = [&words](const size_t from, const size_t to) {
    std::string joined(words[from]);
    for (size_t i = from + 1; i < to; ++i) joined.append(" ").append(words[i]);
    return joined;
  };

  // best[k][i]: the cost of words i.. on exactly k more lines, and where the first of them ends.
  struct Best {
    int64_t cost = std::numeric_limits<int64_t>::max();
    size_t end = 0;
  };
  const size_t deepest = std::min(maxLines, n);
  std::vector<std::vector<Best>> best(deepest + 1, std::vector<Best>(n + 1));
  best[0][n].cost = 0;
  for (size_t i = n; i-- > 0;) {
    for (size_t end = i + 1; end <= n; ++end) {
      const int64_t room = width - measure(line(i, end));
      if (room < 0 && end > i + 1) break;
      int64_t cost = room * room;
      if (end < n && leansOnNext(words[end - 1])) cost += static_cast<int64_t>(width) * width;
      // Decides between two breaks that are about as even as each other.
      if (end < n && startsPart(words[end])) cost -= static_cast<int64_t>(width) * width / 64;
      for (size_t k = 1; k <= deepest; ++k) {
        const Best& rest = best[k - 1][end];
        if (rest.cost == std::numeric_limits<int64_t>::max()) continue;
        if (cost + rest.cost < best[k][i].cost) best[k][i] = {cost + rest.cost, end};
      }
    }
  }
  for (size_t k = 1; k <= deepest; ++k) {
    if (best[k][0].cost == std::numeric_limits<int64_t>::max()) continue;
    for (size_t i = 0, left = k; left > 0; --left) {
      const size_t end = best[left][i].end;
      title.lines.push_back(line(i, end));
      i = end;
    }
    return title;
  }

  // Too long: full lines, and the last one holds whatever is left.
  size_t i = 0;
  while (title.lines.size() + 1 < maxLines) {
    size_t end = i + 1;
    while (end < n && measure(line(i, end + 1)) <= width) ++end;
    title.lines.push_back(line(i, end));
    i = end;
  }
  title.lines.push_back(line(i, n));
  title.whole = false;
  return title;
}

}  // namespace lamplight
