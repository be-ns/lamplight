#include "LampReaderSheet.h"

#if LAMPLIGHT

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>

#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "lamplight/LampWords.h"

using Align = LampPen::Align;
using Button = MappedInputManager::Button;
using Layout = lamplight::ReaderSheetLayout;
using SwipeDir = MappedInputManager::SwipeDir;

namespace {
constexpr int PAGE_WIDTH = 480;
constexpr int LEFT = 28;
constexpr int RIGHT = 452;
constexpr int WIDTH = RIGHT - LEFT;
static_assert(WIDTH == LampReaderSheet::TRACK_LENGTH);
constexpr int MIDDLE = PAGE_WIDTH / 2;
constexpr int WORD_WIDTH = 120;  // Previous, Next
constexpr uint32_t REST_MS = 250;
constexpr StrId TILES[] = {StrId::STR_TOOL_CONTENTS, StrId::STR_TOOL_TEXT, StrId::STR_TOOL_MORE};
constexpr int TILE_COUNT = static_cast<int>(std::size(TILES));

// A sheet over a page that lies on its side stays in the middle.
int originX(const int screenWidth) { return (screenWidth - PAGE_WIDTH) / 2; }
int tileX(const int i) { return LEFT + WIDTH * i / TILE_COUNT; }
int placeOnTrack(const int x, const int steps) { return (std::clamp(x - LEFT, 0, WIDTH) * steps + WIDTH / 2) / WIDTH; }
}  // namespace

void LampReaderSheet::showToolbar(const int screenHeight, const bool chapters) {
  at = Layout::toolbar(screenHeight, chapters);
  open = TOOLBAR;
  count = page = 0;
  steps = chapters ? TRACK_LENGTH : 0;
  dragged = -1;
}

void LampReaderSheet::showPanel(const int screenHeight, const int tile, const int rows, const int from,
                                const int trackSteps) {
  at = Layout::panel(screenHeight, rows, trackSteps > 0);
  open = tile;
  count = rows;
  page = std::clamp(from, 0, std::max(rows - 1, 0)) / at.rowCount;
  steps = trackSteps;
  dragged = -1;
}

bool LampReaderSheet::turnList(const int direction) {
  const int wanted = page + direction;
  if (open == TOOLBAR || wanted < 0 || wanted >= at.pages(count)) return false;
  page = wanted;
  return true;
}

LampReaderSheet::Touch LampReaderSheet::touch(const MappedInputManager& input, const int screenWidth) {
  const int origin = originX(screenWidth);
  int x = 0;
  int y = 0;
  if (dragged >= 0) {
    if (input.isScreenTouchHeld(x, y)) {
      const int place = placeOnTrack(x - origin, steps);
      if (place != dragged) {
        dragged = place;
        moved = true;
        movedAt = millis();
      } else if (moved && millis() - movedAt >= REST_MS) {
        moved = false;
        return {Event::Redraw};
      }
      return {};
    }
    haptic_feedback::touchAction();
    return {Event::Track, dragged.exchange(-1)};
  }
  const auto onTrack = [this](const int py) {
    return steps > 0 && py >= at.track - Layout::TOUCH / 2 && py < at.track + Layout::TOUCH / 2;
  };
  if (input.wasScreenTouchPressed(x, y) && onTrack(y)) {
    dragged = placeOnTrack(x - origin, steps);
    moved = true;
    movedAt = millis();
    return {};
  }

  if (input.wasScreenTapped(x, y)) {
    x -= origin;
    Touch hit;
    if (y < at.top) {
      hit = {Event::Close};
    } else if (y >= at.tiles - 8 && y < at.tiles + Layout::TILE_HEIGHT + 8) {
      hit = {Event::Tile, std::clamp((x - LEFT) * TILE_COUNT / WIDTH, 0, TILE_COUNT - 1)};
    } else if (open == TOOLBAR) {
      const bool inRow = steps > 0 && y >= at.track + Layout::TOUCH / 2;
      if (inRow && x < LEFT + WORD_WIDTH) hit = {Event::Previous};
      if (inRow && x >= RIGHT - WORD_WIDTH) hit = {Event::Next};
    } else if (y >= at.rows) {
      const int row = page * at.rowCount + (y - at.rows) / Layout::ROW_HEIGHT;
      if ((y - at.rows) / Layout::ROW_HEIGHT < at.rowCount && row < count) hit = {Event::Row, row};
    }
    if (hit.event != Event::None) haptic_feedback::touchAction();
    return hit;
  }

  const SwipeDir swipe = input.wasSwipe();
  if (swipe == SwipeDir::Up || swipe == SwipeDir::Down) {
    if (turnList(swipe == SwipeDir::Up ? 1 : -1)) return {Event::Redraw};
    if (swipe == SwipeDir::Down) return {Event::Close};  // push it away
    return {};
  }
  if (input.wasReleased(Button::Back)) return {Event::Close};
  return {};
}

void LampReaderSheet::drawTrack(LampPen& pen, const Content& content, const int position) const {
  const int y = at.track;
  pen.across(LEFT, RIGHT, y);
  if (steps == TRACK_LENGTH) {
    for (const int joint : content.joints) pen.node(LEFT + joint, y, 3);
  } else {
    for (int i = 0; i <= steps; ++i) pen.down(LEFT + (WIDTH - 1) * i / steps, y - 5, y + 6);
  }
  const int knob = LEFT + WIDTH * position / steps;
  if (position > 0) pen.across(LEFT, knob, y - 1, 3);
  pen.node(knob, y, 12, false);
  pen.node(knob, y, 9);
}

void LampReaderSheet::draw(GfxRenderer& renderer, const Content& content) const {
  const int screenWidth = renderer.getScreenWidth();
  renderer.fillRect(0, at.top, screenWidth, renderer.getScreenHeight() - at.top, false);
  renderer.fillRect(0, at.top, screenWidth, 2, true);
  LampPen pen(renderer, originX(screenWidth));
  pen.fill({MIDDLE - 26, at.top + 14, 52, 4});

  const int drag = dragged;
  const int position = drag >= 0 ? drag : content.position;
  if (open == TOOLBAR) {
    if (steps > 0) {
      pen.text(lamptype::TITLE_ROW, MIDDLE, at.heading, content.trackText(position), Align::Center, WIDTH);
      drawTrack(pen, content, position);
      pen.text(lamptype::BUTTON_SMALL, LEFT, at.words, tr(STR_LAMP_PREVIOUS), Align::Left, WORD_WIDTH);
      pen.text(lamptype::BUTTON_SMALL, RIGHT, at.words, tr(STR_LAMP_NEXT), Align::Right, WORD_WIDTH);
    }
    pen.text(lamptype::META, MIDDLE, at.words, content.time, Align::Center, WIDTH - (steps > 0 ? 2 * WORD_WIDTH : 0));
  } else {
    pen.label(LEFT, at.heading, content.heading, Align::Left, WIDTH - 100);
    if (steps > 0) {
      pen.text(lamptype::META, RIGHT, at.heading, content.trackText(position), Align::Right);
      drawTrack(pen, content, position);
    } else {
      pen.text(lamptype::META, RIGHT, at.heading, lamplight::pageText(page + 1, at.pages(count)), Align::Right);
    }
    pen.across(LEFT, RIGHT, at.rows);
    for (int i = 0; i < at.rowCount && page * at.rowCount + i < count; ++i) {
      const Row row = content.row(page * at.rowCount + i);
      const int top = at.rows + i * Layout::ROW_HEIGHT;
      const int baseline = top + 41;
      const int left = LEFT + std::min(row.level, 3) * 20;
      if (i > 0) pen.dotted(LEFT, RIGHT, top);
      const int valueWidth = row.value.empty() ? 0 : pen.width(lamptype::META, row.value) + 16;
      pen.text(lamptype::BUTTON_SMALL, left, baseline, row.text, Align::Left, RIGHT - left - valueWidth - 28);
      if (valueWidth > 0) pen.text(lamptype::META, RIGHT, baseline, row.value, Align::Right);
      if (row.here) pen.node(RIGHT - 7, top + Layout::ROW_HEIGHT / 2, 5);
    }
  }

  const LampRect tiles{LEFT, at.tiles, WIDTH, Layout::TILE_HEIGHT};
  pen.frame(tiles);
  for (int i = 0; i < TILE_COUNT; ++i) {
    const LampRect tile{tileX(i), tiles.y, tileX(i + 1) - tileX(i), tiles.h};
    if (i == open) pen.fill(tile);
    pen.text(lamptype::BUTTON_SMALL, tile.x + tile.w / 2, tiles.y + 40, I18N.get(TILES[i]), Align::Center, tile.w - 12,
             i != open);
  }
  for (int i = 1; i < TILE_COUNT; ++i) {
    pen.down(tileX(i), tiles.y, tiles.bottom());
    pen.node(tileX(i), tiles.y, 3);
    pen.node(tileX(i), tiles.bottom() - 1, 3);
  }
}

#endif
