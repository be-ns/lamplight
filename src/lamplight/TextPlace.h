#pragma once

#include <algorithm>
#include <cstdint>

#include "Shelf.h"

// Where a page lies in the text of a piece, and the time that is left from there. The line at
// the foot of a page and Home both count with this, so they agree. docs/lamplight/spec.md, "Time left".
namespace lamplight {

// The files of a book that hold its text. Sizes are those the book counts its progress with.
struct TextRange {
  int first = 0;
  int last = 0;
  uint32_t start = 0;  // size of all files before the first
  uint32_t end = 0;    // and through the last
};

// An article has its text in one file: press calls it text.xhtml, in others it is the longest.
// The opener before it and the sources after it are not text. In a book or a lesson all files are.
template <class Book>
TextRange textOf(const Book& book, const bool isArticle) {
  const int count = book.getSpineItemsCount();
  if (!isArticle) return {0, count - 1, 0, static_cast<uint32_t>(book.getCumulativeSpineItemSize(count - 1))};
  TextRange text;
  uint32_t before = 0;
  for (int i = 0; i < count; ++i) {
    const auto through = static_cast<uint32_t>(book.getCumulativeSpineItemSize(i));
    const bool named = book.getSpineItem(i).href.ends_with("text.xhtml");
    if (named || through - before > text.end - text.start) text = {i, i, before, through};
    if (named) break;
    before = through;
  }
  return text;
}

struct PageRef {
  int spine = 0;
  int page = 0;
  int pages = 0;         // in this file, 0 = not known
  uint32_t before = 0;   // size of the files before this one
  uint32_t through = 0;  // and with this one
};

struct TextPlace {
  float start = 0;        // the part of the text before the page. The time that is left counts from here
  float end = 0;          // the same with the page. The rule goes to here
  bool lastPage = false;  // fewer than two pages of text follow
};

constexpr TextPlace placeOf(const PageRef& at, const TextRange& text) {
  if (at.spine < text.first) return {};
  if (at.spine > text.last) return {1, 1, true};
  const auto file = static_cast<float>(at.through - at.before);
  const auto partUntil = [&](const int page) {
    const float read = at.pages > 0 ? file * static_cast<float>(page) / static_cast<float>(at.pages) : 0;
    const auto size = static_cast<float>(std::max<uint32_t>(text.end - text.start, 1));
    return std::clamp((static_cast<float>(at.before - text.start) + read) / size, 0.0f, 1.0f);
  };
  TextPlace place{partUntil(at.page), partUntil(at.page + 1)};
  if (at.pages <= 0) return place;
  const int here = std::max(0, at.pages - at.page - 1);
  const int files = text.last - at.spine;
  if (here == 0 && files == 1) {
    // Of the one file that follows only the size is known.
    place.lastPage = static_cast<float>(text.end - at.through) * static_cast<float>(at.pages) < 1.5f * file;
  } else {
    place.lastPage = here + files < 2;  // a file has at least one page
  }
  return place;
}

constexpr TimeLeft timeLeft(const uint32_t words, const TextPlace& place, const uint16_t pace) {
  if (place.lastPage) return {TimeLeft::Unit::LastPage, 0};
  return timeFor(static_cast<uint32_t>(static_cast<double>(words) * (1.0 - place.start) + 0.5), pace);
}

}  // namespace lamplight
