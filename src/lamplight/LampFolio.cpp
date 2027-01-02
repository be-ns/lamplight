#include "LampFolio.h"

#if LAMPLIGHT

#include <Epub.h>
#include <Epub/Section.h>
#include <GfxRenderer.h>

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <iterator>

#include "CrossPointSettings.h"
#include "LampPen.h"
#include "LampShelf.h"
#include "LampWords.h"
#include "PageFrame.h"

using lamplight::ChapterRef;

namespace {

constexpr int STAR_ROOM = 10;  // of the rule, on both sides of the star

// The part of the book before a page of a spine item.
float placeOf(const Epub& epub, const int spine, const int page, const int pages) {
  return epub.calculateProgress(spine, static_cast<float>(page) / static_cast<float>(std::max(pages, 1)));
}

// The first page that press makes for an article: complete as it is, and made to be seen.
bool startsWithOpener(const Epub& epub) {
  return epub.getSpineItemsCount() > 1 && epub.getSpineItem(0).href.ends_with("opener.xhtml");
}

// What is read ends in a star, and the line is its trail. A few sparks lie behind it, in other
// places on each page. `falls`: it has a tail as well.
void drawStar(LampPen& pen, const int left, const int y, const int read, const bool falls) {
  const int x = left + read;
  pen.fill({x - STAR_ROOM, y - 1, 2 * STAR_ROOM + 1, 3}, false);
  pen.star(x, y, 7);
  const int spark = 19 + read * 7 % 11;
  if (falls && read > 34) {
    // Thin where it comes from, and it ends at the star.
    constexpr int TAIL = 26;
    for (int i = 0; i < TAIL; ++i) {
      if (i < 8 && i % 3 == 0) continue;
      pen.fill({x - 7 - TAIL + i, y - 11 + 8 * i / TAIL, 1, i < TAIL / 2 ? 1 : 2});
    }
  } else if (spark < read) {
    pen.node(x - spark, y - 7, 1);
  }
  const int speck = 36 + read * 5 % 13;
  if (speck < read) pen.fill({x - speck, y - 6, 2, 2});
  const int dust = 14 + read * 3 % 17;
  if (dust < read) pen.fill({x - dust, y + 5, 1, 1});
}

}  // namespace

int LampFolio::firstPageOf(const Epub& epub) {
  if (startsWithOpener(epub)) return 0;
  return lamplight::firstTextFile(epub.getSpineItemsCount(), [&epub](const int i) {
    return epub.getCumulativeSpineItemSize(i) - (i > 0 ? epub.getCumulativeSpineItemSize(i - 1) : 0);
  });
}

void LampFolio::open(const std::string& path, const Epub& epub) {
  *this = {};
  LampPiece piece;
  if (LAMP_SHELF.describe(path, piece)) words = piece.words;
  marginal = lamplight::marginalFor(epub.getTitle(), std::size(lamplight::MARGIN));
  pace = LAMP_SHELF.wordsPerMinute();
  const auto& sources = LAMP_SHELF.sources();
  const auto kind = piece.source < sources.size() ? sources[piece.source].kind : lamplight::SourceKind::Books;
  const bool isArticle = kind == lamplight::SourceKind::Magazine;
  text = lamplight::textOf(epub, isArticle);
  if (isArticle) textSpine = text.first;
  // The shelf guesses the length of a book that was never opened. Here it is known.
  if (kind == lamplight::SourceKind::Books) words = lamplight::wordsInBytes(epub.getBookSize());
  byChapter = kind == lamplight::SourceKind::Books && epub.getTocItemsCount() > 1;
  hasOpener = startsWithOpener(epub);
  if (textSpine >= 0) {
    folio.textStart = placeOf(epub, textSpine, 0, 1);
    folio.textEnd = placeOf(epub, textSpine, 1, 1);
  }
}

void LampFolio::turnTo(const Epub& epub, const Section& section, const int spine) {
  const int pages = section.estimatedTotalPages();
  const int page = section.currentPage;
  folio.pageStart = placeOf(epub, spine, page, pages);
  folio.pageEnd = placeOf(epub, spine, page + 1, pages);
  const auto size = [&epub](const int i) {
    return i < 0 ? 0 : static_cast<uint32_t>(epub.getCumulativeSpineItemSize(i));
  };
  place = lamplight::placeOf({spine, page, pages, size(spine - 1), size(spine)}, text);
  hidden = hasOpener && spine == 0;
  // Not before the pages of this file are counted, or the drawing could move to another page.
  const bool counted = !section.isBuilding() && !section.isPartial();
  drawsInMargin = SETTINGS.marginDrawings && !hidden && counted && folio.holds(marginal.place);

  // While a chapter is laid out, the number of its pages is a guess that gets better.
  const bool changed = spine != knownSpine || pages != knownPages;
  knownSpine = spine;
  knownPages = pages;
  if (changed) {
    findNodes(epub, section, spine, pages);
    if (folio.pastText()) {
      const int entry = epub.getTocIndexForSpineIndex(spine);
      heading = entry < 0 ? "" : epub.getTocItem(entry).title;
    }
  }
  if (byChapter && (changed || page < chapterFrom || page >= chapterUntil)) findChapter(epub, section, spine, pages);
}

void LampFolio::findChapter(const Epub& epub, const Section& section, const int spine, const int pages) {
  const int count = epub.getTocItemsCount();
  const auto at = [&epub](const size_t i) {
    const auto entry = epub.getTocItem(static_cast<int>(i));
    return ChapterRef{entry.spineIndex, entry.level};
  };
  // The first entry of this file, or the one that the file continues.
  const int first = epub.getTocIndexForSpineIndex(spine);
  int next = 0;
  chapterFrom = 0;
  if (first >= 0) {
    int entry = first;
    if (first + 1 < count && at(first + 1).spine == spine) {
      entry = std::max(first, section.getTocIndexForPage(section.currentPage));
      const uint8_t level = at(first).level;
      while (entry > first && at(entry).level > level) --entry;
      chapterFrom = section.currentPage;
    }
    next = static_cast<int>(lamplight::nextChapter(static_cast<size_t>(entry), static_cast<size_t>(count), at));
  }

  chapterUntil = INT_MAX;
  folio.chapterEnd = folio.textEnd;
  if (next >= count) return;
  const auto after = epub.getTocItem(next);
  if (after.spineIndex > spine) {
    folio.chapterEnd = placeOf(epub, after.spineIndex, 0, 1);
  } else if (after.spineIndex == spine) {
    // Not found yet: the chapter goes at least to the end of what is laid out.
    const auto start = section.findAnchor(after.anchor);
    if (start && *start > section.currentPage) chapterUntil = *start;
    folio.chapterEnd = placeOf(epub, spine, start && *start > section.currentPage ? *start : pages, pages);
  }
}

void LampFolio::findNodes(const Epub& epub, const Section& section, const int spine, const int pages) {
  // The headings of an article are all in one file. Other pages have nothing to add.
  if (textSpine >= 0 && spine != textSpine) return;
  const int count = epub.getTocItemsCount();
  folio.nodes.clear();
  std::vector<float> nodes;
  for (int i = 0; i < count; ++i) {
    const auto entry = epub.getTocItem(i);
    if (entry.spineIndex < 0 || (textSpine >= 0 && entry.spineIndex != textSpine)) continue;
    if (nodes.size() == lamplight::Folio::MOST_NODES + 1) return;  // too many to be shown
    int page = 0;
    if (!entry.anchor.empty() && entry.spineIndex == spine) {
      page = section.findAnchor(entry.anchor).value_or(0);
    }
    nodes.push_back(placeOf(epub, entry.spineIndex, page, entry.spineIndex == spine ? pages : 1));
  }
  std::sort(nodes.begin(), nodes.end());
  folio.nodes = std::move(nodes);
}

std::string LampFolio::timeLeft() const {
  if (words == 0 || folio.pastText()) return "";
  return lamplight::timeLeftText(lamplight::timeLeft(words, place, pace));
}

void LampFolio::draw(GfxRenderer& renderer, const PageFrame& frame, const std::string& notice,
                     const bool bookmarked) const {
  LampPen pen(renderer);
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const int left = frame.left;
  const int right = width - frame.right;

  if (bookmarked) {
    // A ribbon from the top edge.
    constexpr int RIBBON = 12;
    const LampRect ribbon{right - RIBBON, 0, RIBBON, 30};
    pen.fill(ribbon);
    for (int i = 0; i < RIBBON / 2; ++i) {
      pen.fill({ribbon.x + i, ribbon.bottom() + i - RIBBON / 2, RIBBON - 2 * i, 1}, false);
    }
  }
  if (hidden && notice.empty()) return;

  if (!hidden) {
    const int y = height - PageFrame::RULE_FROM_BOTTOM;
    const int length = right - left;
    pen.across(left, right, y);
    const int read = folio.along(folio.pageEnd, length);
    pen.fill({left, y - 1, read, 3});
    for (const int joint : folio.joints(length)) {
      if (std::abs(joint - read) > STAR_ROOM) pen.node(left + joint, y, 3);
    }
    drawStar(pen, left, y, read, folio.startsSection() || read == length);

    // Between the text, or the notes under it, and the rule.
    constexpr int SIZE = 24;
    constexpr int ABOVE_RULE = 2;
    if (drawsInMargin && y - ABOVE_RULE - SIZE >= height - frame.bottom) {
      // At the other end when the star and its tail are here.
      const int x = read > length - 2 * SIZE ? left + SIZE / 2 : right - SIZE / 2;
      pen.ornament(lamplight::MARGIN[marginal.drawing], x, y - ABOVE_RULE - SIZE / 2);
    }
  }

  std::string line = notice;
  if (line.empty() && folio.pastText()) line = heading;
  if (line.empty() && words > 0) {
    line = byChapter ? lamplight::chapterLeftText(folio.leftInChapter(words, pace)) : timeLeft();
  }
  pen.text(lamptype::META, width / 2, height - PageFrame::FOLIO_FROM_BOTTOM, line, LampPen::Align::Center,
           right - left);
}

#endif
