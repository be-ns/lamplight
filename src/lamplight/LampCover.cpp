#include "LampCover.h"

#if LAMPLIGHT

#include <GfxRenderer.h>

#include "LampPen.h"
#include "LampShelf.h"
#include "TitleStack.h"

using Align = LampPen::Align;

namespace {
constexpr int MIDDLE = 240;
constexpr LampRect OUTER{30, 30, 420, 740};
constexpr LampRect INNER{37, 37, 406, 726};
constexpr int TEXT_WIDTH = 370;
constexpr int TITLE_TOP = 150;
constexpr int LAMP_Y = 510;
constexpr int LAMP_TOP = 418;
constexpr int AUTHOR_BASELINE = 700;
constexpr LampType AUTHOR{lamptype::TEXT, 15, EpdFontFamily::ITALIC};

LampType titleType(const int points) { return {lamptype::DISPLAY_CUT, static_cast<uint8_t>(points)}; }
}  // namespace

void lamplight::drawTypesetCover(GfxRenderer& renderer, const std::string& path) {
  LampPiece piece;
  const bool known = !path.empty() && LAMP_SHELF.describe(path, piece) && !piece.title.empty();
  // It is read in the light of the room.
  LAMP_FONTS.useInk(renderer, false);
  renderer.clearScreen();
  LampPen pen(renderer);
  pen.frame(OUTER, 2);
  pen.frame(INNER);
  for (const int x : {34, 445}) {
    for (const int y : {34, 765}) pen.node(x, y, 5);
  }
  if (!known) {
    pen.ornament(LAMP_205, MIDDLE, 400);
    return;
  }

  // A magazine is worth naming. "Books" is only a folder.
  if (piece.source != LampPiece::NO_SOURCE && LAMP_SHELF.sources()[piece.source].kind != SourceKind::Books) {
    pen.label(MIDDLE, 90, LAMP_SHELF.sources()[piece.source].title, Align::Center, TEXT_WIDTH);
  }

  const std::string title = LampPen::capitals(piece.title);
  const auto measure = [&pen](const std::string& line, const int points) { return pen.width(titleType(points), line); };
  constexpr int AIR = 24;  // above the lamp, and above the author
  auto stacked = stackTitle(title, TEXT_WIDTH, LAMP_TOP - AIR - TITLE_TOP, measure);
  // The title matters more than the lamp.
  if (stacked.whole) {
    pen.ornament(LAMP_205, MIDDLE, LAMP_Y);
  } else {
    stacked = stackTitle(title, TEXT_WIDTH, AUTHOR_BASELINE - 40 - AIR - TITLE_TOP, measure);
  }
  int top = TITLE_TOP;
  for (const StackLine& line : stacked.lines) {
    const int cap = TitleStack::capHeight(line.points);
    pen.text(titleType(line.points), MIDDLE, top + cap, line.text, Align::Center, TEXT_WIDTH);
    top += cap + stacked.gap;
  }
  pen.text(AUTHOR, MIDDLE, AUTHOR_BASELINE, piece.author, Align::Center, TEXT_WIDTH);
}

#endif
