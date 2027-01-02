#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "Shelf.h"

// The line at the foot of a page: how much is read, and the time that is left. All places
// are parts of the whole book, 0 to 1. docs/lamplight/spec.md, "Reader".
namespace lamplight {

// The file with the first page of the text, for a book that does not say it. Covers and title
// pages come first, and they are much shorter than what follows them.
template <class SizeOf>
int firstTextFile(const int count, const SizeOf& sizeOf) {
  constexpr size_t MOST_BYTES = 1000;  // less than half a page of words, with the tags
  size_t longest = 0;
  for (int i = 0; i < count; ++i) longest = std::max<size_t>(longest, sizeOf(i));
  int first = 0;
  while (first + 1 < count && sizeOf(first) < MOST_BYTES && sizeOf(first) * 4 < longest) ++first;
  return first;
}

// One entry of a book's table of contents.
struct ChapterRef {
  int16_t spine = -1;
  uint8_t level = 0;
};

// The entry after which the chapter that starts with entry `from` is over. Parts of a
// chapter in the same file belong to it. Returns the count when nothing follows.
template <class At>
size_t nextChapter(const size_t from, const size_t count, const At& at) {
  const ChapterRef start = at(from);
  for (size_t i = from + 1; i < count; ++i) {
    const ChapterRef next = at(i);
    if (next.spine != start.spine || next.level <= start.level) return i;
  }
  return count;
}

// The entry with which the chapter starts that this entry is a part of.
template <class At>
size_t chapterStart(const size_t entry, const At& at) {
  size_t start = entry;
  for (size_t i = entry; i > 0 && at(i - 1).spine == at(entry).spine; --i) {
    if (at(i - 1).level < at(start).level) start = i - 1;
  }
  return start;
}

struct Folio {
  static constexpr size_t MOST_NODES = 12;

  float pageStart = 0;
  float pageEnd = 0;
  float textStart = 0;       // the rule goes from here
  float textEnd = 1;         // to here. The sources of an article come after it
  float chapterEnd = 1;      // the same as `textEnd` when the time is not told by chapter
  std::vector<float> nodes;  // where sections start

  // In the whole text it is lamplight::timeLeft(). The last page is the same here: fewer than two follow.
  TimeLeft leftInChapter(const uint32_t words, const uint16_t pace) const {
    if (chapterEnd - pageEnd < 1.5f * (pageEnd - pageStart) + HAIR) return {TimeLeft::Unit::LastPage, 0};
    const float part = (chapterEnd - pageStart) / std::max(textEnd - textStart, HAIR);
    return timeFor(static_cast<uint32_t>(static_cast<float>(words) * part + 0.5f), pace);
  }

  bool pastText() const { return pageStart >= textEnd; }

  // Whether a place in the text, 0 to 1, is on this page.
  bool holds(const float place) const {
    const float at = textStart + place * (textEnd - textStart);
    return pageStart <= at && at < pageEnd;
  }

  // Whether a section with a joint starts on this page. The start of the text is not one.
  bool startsSection() const {
    return nodes.size() <= MOST_NODES && std::any_of(nodes.begin(), nodes.end(), [this](const float node) {
             return node > textStart + HAIR && node >= pageStart && node < pageEnd;
           });
  }

  // Pixels from the left end of a rule of this length.
  int along(const float place, const int length) const {
    const float part = (place - textStart) / std::max(textEnd - textStart, HAIR);
    return static_cast<int>(std::lround(std::clamp(part, 0.0f, 1.0f) * static_cast<float>(length)));
  }

  // Where joints go on a rule of this length: never on its ends, and never touching.
  std::vector<int> joints(const int length) const {
    constexpr int APART = 10;
    std::vector<int> at;
    if (nodes.size() > MOST_NODES) return at;
    for (const float node : nodes) {
      const int x = along(node, length);
      if (x < APART || x > length - APART || (!at.empty() && x - at.back() < APART)) continue;
      at.push_back(x);
    }
    return at;
  }

 private:
  static constexpr float HAIR = 0.00001f;
};

}  // namespace lamplight
