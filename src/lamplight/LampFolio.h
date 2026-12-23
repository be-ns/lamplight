#pragma once

#if LAMPLIGHT

#include <cstdint>
#include <string>

#include "Folio.h"
#include "Marginalia.h"
#include "TextPlace.h"

class Epub;
class GfxRenderer;
class Section;
struct PageFrame;

// The folio of the book that is open: a rule that fills as the book is read, and one line
// with the time that is left. On one page a small drawing stands on the rule.
class LampFolio {
 public:
  // The spine item to open a book on, when the book itself does not say where its text starts.
  static int firstPageOf(const Epub& epub);
  // From the main loop, before the first page is drawn.
  void open(const std::string& path, const Epub& epub);
  // The page that is drawn next. Under RenderLock, like all that follows.
  void turnTo(const Epub& epub, const Section& section, int spine);
  // `notice`, when there is one, takes the place of the time.
  void draw(GfxRenderer& renderer, const PageFrame& frame, const std::string& notice, bool bookmarked) const;

  // What is left of the whole piece, also in a book with chapters. Empty after the end of the text.
  std::string timeLeft() const;
  bool chapters() const { return byChapter; }
  // Where the page and the chapters are on a rule of this length.
  int along(const int length) const { return folio.along(folio.pageStart, length); }
  std::vector<int> joints(const int length) const { return folio.joints(length); }

 private:
  void findChapter(const Epub& epub, const Section& section, int spine, int pages);
  void findNodes(const Epub& epub, const Section& section, int spine, int pages);

  lamplight::Folio folio;
  lamplight::TextRange text;
  lamplight::TextPlace place;  // of the page in the text, as Home counts it
  std::string heading;         // of the pages after the text
  uint32_t words = 0;
  uint16_t pace = lamplight::START_PACE;
  int textSpine = -1;      // the file that holds an article, else the whole book is text
  bool byChapter = false;  // a book with chapters
  bool hasOpener = false;  // its first page is complete as it is
  bool hidden = false;     // on that page
  lamplight::Marginal marginal;
  bool drawsInMargin = false;  // on this page
  int knownSpine = -1;         // what the chapter and the nodes were found for
  int knownPages = -1;
  int chapterFrom = 0;  // pages of that spine item in the same chapter
  int chapterUntil = 0;
};

#endif
