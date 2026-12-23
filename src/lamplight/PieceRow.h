#pragma once

#if LAMPLIGHT

#include <string>

#include "LampPen.h"
#include "LampShelf.h"

// A piece in a list: time, title and byline. It looks the same on every screen.
struct PieceRow {
  std::string path;
  std::string title;
  std::string author;
  std::string state;   // "reading", "read" or "dropped", after the author
  std::string number;  // the time it takes, or what is left of it; empty when it is not known
  std::string unit;
  bool isNew = false;

  static PieceRow of(const LampPiece& piece, bool showState);

  struct Style {
    LampType title;
    int line;   // from each baseline of the row to the next
    int timeX;  // the middle of the time
    int titleX;
    int right;
  };
  void draw(LampPen& pen, const LampRect& row, const Style& style) const;
};

#endif
