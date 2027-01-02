#include "LampContentsScreen.h"

#if LAMPLIGHT

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "LampSortScreen.h"
#include "lamplight/LampWords.h"

using Align = LampPen::Align;

namespace {
constexpr int MIDDLE = 240;
constexpr int ROWS_TOP = 122;
constexpr int ROW_HEIGHT = 120;
constexpr int DIVIDER_X = 98;
constexpr LampRect SORT_AREA{372, 62, 108, 58};
constexpr PieceRow::Style ROW{lamptype::TITLE_CONTENTS, 32, 63, 116, 452};
constexpr PieceRow::Style NEW_ROW{lamptype::TITLE_CONTENTS, 32, 63, 116, 434};  // beside its mark
}  // namespace

LampContentsScreen::LampContentsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, PieceFilter wanted,
                                       std::string title)
    : LampScreen("LampContents", renderer, mappedInput), filter(std::move(wanted)), heading(std::move(title)) {}

void LampContentsScreen::onEnter() {
  loadList();
  loadPage(0);
  LampScreen::onEnter();
}

void LampContentsScreen::loadList() {
  RenderLock lock;  // The display task draws from these.
  label = LAMP_SHELF.sources()[filter.source].title;
  list.load(LAMP_SHELF, filter);
}

void LampContentsScreen::loadPage(const size_t wanted) {
  const size_t shown = std::min(wanted, pages() > 0 ? pages() - 1 : 0);
  std::vector<PieceRow> loaded;
  for (const LampPiece& piece : list.page(LAMP_SHELF, shown * ROWS, ROWS)) loaded.push_back(PieceRow::of(piece, true));
  RenderLock lock;
  page = shown;
  rows = std::move(loaded);
}

LampRect LampContentsScreen::rowRect(const int row) { return {LEFT, ROWS_TOP + row * ROW_HEIGHT, WIDTH, ROW_HEIGHT}; }

int LampContentsScreen::placeAt(const int x, const int y) const {
  if (!rows.empty() && SORT_AREA.contains(x, y)) return SORT;
  const int row = y < ROWS_TOP ? NOWHERE : (y - ROWS_TOP) / ROW_HEIGHT;
  return row >= 0 && static_cast<size_t>(row) < rows.size() ? row : NOWHERE;
}

void LampContentsScreen::open(const int place) {
  if (place != SORT) {
    openPiece(rows[static_cast<size_t>(place)].path);
    return;
  }
  auto screen = makeUniqueNoThrow<LampSortScreen>(renderer, mappedInput, filter);
  if (!screen) {
    LOG_ERR("LAMP", "OOM: sort screen");
    return;
  }
  startActivityForResult(std::move(screen), [this](const ActivityResult&) {
    loadList();
    loadPage(page);
  });
}

void LampContentsScreen::hold(const int place) {
  if (place == SORT) return;
  showMenu(place, rowRect(place), {StrId::STR_LAMP_READ_NEXT, StrId::STR_LAMP_DROP});
}

void LampContentsScreen::chosen(const int place, const StrId item) {
  const std::string path = rows[static_cast<size_t>(place)].path;
  if (item == StrId::STR_LAMP_DROP) {
    // The row stays where it is until the list is opened again, and says "dropped".
    LAMP_SHELF.drop(path);
    loadPage(page);
    return;
  }
  const std::string movedOut = LAMP_SHELF.readNext(path);
  loadPage(page);  // it is no longer dropped
  LampPiece piece;
  if (!movedOut.empty() && LAMP_SHELF.describe(movedOut, piece)) {
    say(lamplight::named(tr(STR_LAMP_NEXT_IS_FULL), piece.title));
  }
}

void LampContentsScreen::step(const int direction) {
  if (direction < 0 ? page == 0 : page + 1 >= pages()) return;
  loadPage(direction < 0 ? page - 1 : page + 1);
  requestUpdate();
}

void LampContentsScreen::swiped(const MappedInputManager::SwipeDir direction) {
  if (direction == MappedInputManager::SwipeDir::Up) step(1);
  if (direction == MappedInputManager::SwipeDir::Down) step(-1);
}

void LampContentsScreen::draw(LampPen& pen) {
  pen.label(MIDDLE, 42, label, Align::Center, WIDTH);
  pen.doubleRule(LEFT, RIGHT, 58);
  if (rows.empty()) {
    int baseline = 366;
    for (const std::string& line : pen.lines(lamptype::BODY, tr(STR_LAMP_EMPTY_SOURCE), 340, 3)) {
      pen.text(lamptype::BODY, MIDDLE, baseline, line, Align::Center);
      baseline += 34;
    }
    return;
  }
  const std::string title =
      heading.empty() ? lamplight::counted(tr(STR_LAMP_HERE), static_cast<unsigned>(list.size())) : heading;
  const std::string sort = tr(STR_LAMP_SORT);
  // In the middle, with the same room on both sides.
  const int beside = pen.width(lamptype::META, sort) + 16;
  pen.text(lamptype::HEADING, MIDDLE, 102, title, Align::Center, WIDTH - 2 * beside);
  pen.text(lamptype::META, RIGHT, 102, sort, Align::Right);

  const int bottom = rowRect(static_cast<int>(rows.size()) - 1).bottom();
  pen.across(LEFT, RIGHT, ROWS_TOP);
  pen.across(LEFT, RIGHT, bottom);
  pen.down(DIVIDER_X, ROWS_TOP, bottom);
  pen.node(DIVIDER_X, ROWS_TOP, 3);
  pen.node(DIVIDER_X, bottom, 3);
  for (size_t i = 0; i < rows.size(); ++i) {
    const LampRect row = rowRect(static_cast<int>(i));
    if (i > 0) pen.dotted(LEFT, RIGHT, row.y);
    rows[i].draw(pen, row, rows[i].isNew ? NEW_ROW : ROW);
    if (rows[i].isNew) pen.node(445, row.y + row.h / 2, 5);
  }
  pen.text(lamptype::META, MIDDLE, 764, lamplight::pageText(page + 1, pages()), Align::Center);
}

#endif
