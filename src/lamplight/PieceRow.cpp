#include "PieceRow.h"

#if LAMPLIGHT

#include <I18n.h>

#include <algorithm>

#include "LampWords.h"

using lamplight::PieceState;

namespace {
// The state is never cut, the author is.
std::string bylineOf(LampPen& pen, const PieceRow& row, const int room) {
  const std::string end = row.author.empty() || row.state.empty() ? row.state : ", " + row.state;
  const auto author = pen.lines(lamptype::BYLINE, row.author, room - pen.width(lamptype::BYLINE, end), 1);
  return author.empty() ? row.state : author.front() + end;
}
}  // namespace

PieceRow PieceRow::of(const LampPiece& piece, const bool showState) {
  PieceRow row;
  row.path = piece.path;
  row.title = piece.title;
  row.author = piece.author;
  row.isNew = piece.state == PieceState::New;
  if (showState && piece.state == PieceState::Reading) row.state = tr(STR_LAMP_READING);
  if (showState && piece.state == PieceState::Finished) row.state = tr(STR_LAMP_READ);
  if (showState && piece.state == PieceState::Dropped) row.state = tr(STR_LAMP_DROPPED);
  if (piece.words > 0) {
    const auto length = lamplight::lengthOf(LAMP_SHELF.timeLeft(piece));
    row.number = length.number;
    row.unit = length.unit;
  }
  return row;
}

void PieceRow::draw(LampPen& pen, const LampRect& row, const Style& style) const {
  // Rows below this height hold two lines: a long title takes the byline's place.
  constexpr int ROOM_FOR_THREE = 100;
  const int room = style.right - style.titleX;

  LampType type = style.title;
  bool whole = true;
  std::vector<std::string> lines = pen.lines(type, title, room, 2, &whole);
  if (!whole) {
    // One size less often saves the last word.
    LampType smaller = type;
    --smaller.points;
    std::vector<std::string> fitted = pen.lines(smaller, title, room, 2, &whole);
    if (whole) {
      type = smaller;
      lines = std::move(fitted);
    }
  }
  std::string byline;
  if (lines.size() < 2 || row.h >= ROOM_FOR_THREE) byline = bylineOf(pen, *this, room);

  // One set of baselines for both columns: the number stands on the first, the unit on the second.
  const int count = static_cast<int>(lines.size()) + (byline.empty() ? 0 : 1);
  const int steps = std::max(count, number.empty() ? 1 : 2) - 1;
  const int cap = LampPen::capHeight(style.title);
  const int first = row.y + (row.h - cap - steps * style.line) / 2 + cap;
  int baseline = first;
  for (const std::string& line : lines) {
    pen.text(type, style.titleX, baseline, line);
    baseline += style.line;
  }
  pen.text(lamptype::BYLINE, style.titleX, baseline, byline);
  if (number.empty()) return;
  pen.text(lamptype::NUMERAL_TIME, style.timeX, first, number, LampPen::Align::Center);
  pen.text(lamptype::META, style.timeX, first + style.line, unit, LampPen::Align::Center);
}

#endif
