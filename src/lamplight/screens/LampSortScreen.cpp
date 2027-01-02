#include "LampSortScreen.h"

#if LAMPLIGHT

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>

#include <algorithm>

#include "lamplight/LampWords.h"

using Align = LampPen::Align;
using Order = PieceList::Order;

namespace {
constexpr int MIDDLE = 240;
constexpr int ORDERS_TOP = 60;
constexpr int ROWS_TOP = 148;
constexpr int ROW_HEIGHT = 84;
constexpr int HOME_X = 60;
constexpr int READ_X = 420;
constexpr int TITLE_LEFT = 104;
constexpr int TITLE_RIGHT = 376;
constexpr int TITLE_LINE = 30;
constexpr LampType TITLE_TYPE{lamptype::DISPLAY_CUT, 14};

// "Add" is a button. What is on Home has its place there instead, white on black.
void drawHome(LampPen& pen, const int y, const size_t next) {
  constexpr int HEIGHT = 36;
  constexpr int ADD_WIDTH = 60;
  const bool isOn = next > 0;
  const LampType type = isOn ? lamptype::BUTTON : LampType{lamptype::DISPLAY_CUT, 13};
  const int width = isOn ? HEIGHT : ADD_WIDTH;
  const LampRect box{HOME_X - width / 2, y - HEIGHT / 2, width, HEIGHT};
  if (isOn) {
    pen.fill(box);
  } else {
    pen.frame(box);
  }
  pen.text(type, HOME_X, y + LampPen::capHeight(type) / 2, isOn ? std::to_string(next) : tr(STR_LAMP_ADD),
           Align::Center, width - 4, !isOn);
}

bool holds(const std::vector<std::string>& paths, const std::string& path) {
  return std::find(paths.begin(), paths.end(), path) != paths.end();
}

void drawTick(LampPen& pen, const int x, const int y, const bool ticked) {
  constexpr int SIDE = 26;
  pen.frame({x - SIDE / 2, y - SIDE / 2, SIDE, SIDE});
  if (!ticked) return;
  for (int i = 0; i < 6; ++i) pen.fill({x - 8 + i, y - 1 + i, 2, 4});
  for (int i = 0; i < 11; ++i) pen.fill({x - 2 + i, y + 4 - i, 2, 4});
}
}  // namespace

LampSortScreen::LampSortScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, PieceFilter wanted)
    : LampScreen("LampSort", renderer, mappedInput), filter(std::move(wanted)) {}

void LampSortScreen::onEnter() {
  loadTab(Tab::All);
  LampScreen::onEnter();
}

std::vector<LampSortScreen::Tab> LampSortScreen::tabs() const {
  if (list.isFolder()) return {Tab::All, Tab::Unread, Tab::Chosen};
  return {Tab::All, Tab::Chosen};
}

void LampSortScreen::loadTab(const Tab wanted) {
  {
    RenderLock lock;  // The display task draws from these.
    label = LAMP_SHELF.sources()[filter.source].title;
    tab = wanted;
    if (tab == Tab::Chosen) {
      chosenPaths = LAMP_SHELF.chosenNext();
    } else {
      list.load(LAMP_SHELF, filter, tab == Tab::All ? Order::Newest : Order::ByState);
    }
  }
  loadPage(0);
}

void LampSortScreen::loadPage(const size_t wanted) {
  const size_t shown = std::min(wanted, pages() > 0 ? pages() - 1 : 0);
  std::vector<Row> loaded;
  std::vector<LampPiece> pieces;
  if (tab == Tab::Chosen) {
    for (size_t i = shown * ROWS; i < std::min(size(), (shown + 1) * ROWS); ++i) {
      LampPiece piece;
      if (LAMP_SHELF.describe(chosenPaths[i], piece)) pieces.push_back(std::move(piece));
    }
  } else {
    pieces = list.page(LAMP_SHELF, shown * ROWS, ROWS);
  }
  for (LampPiece& piece : pieces) {
    const size_t next = LAMP_SHELF.placeInNext(piece.path);
    loaded.push_back({std::move(piece.path), std::move(piece.title), next, piece.state});
  }
  RenderLock lock;
  page = shown;
  rows = std::move(loaded);
}

int LampSortScreen::placeAt(const int x, const int y) const {
  if (y < ORDERS_TOP) return NOWHERE;
  if (y < ROWS_TOP - 28) {
    const int count = static_cast<int>(tabs().size());
    return TABS + std::clamp((x - LEFT) * count / WIDTH, 0, count - 1);
  }
  const int row = y < ROWS_TOP ? NOWHERE : (y - ROWS_TOP) / ROW_HEIGHT;
  if (row < 0 || static_cast<size_t>(row) >= rows.size()) return NOWHERE;
  return row * PARTS + (x < TITLE_LEFT - 8 ? ON_HOME : x < TITLE_RIGHT + 8 ? TITLE : READ);
}

void LampSortScreen::open(const int place) {
  if (place >= TABS) {
    loadTab(tabs()[static_cast<size_t>(place - TABS)]);
    requestUpdate();
    return;
  }
  const Row row = rows[static_cast<size_t>(place / PARTS)];
  if (place % PARTS != TITLE && row.state == PieceState::Dropped) dropped.push_back(row.path);
  switch (place % PARTS) {
    case ON_HOME:
      if (row.next > 0) {
        showHomeMenu(place, row);
        return;
      }
      add(row);
      break;
    case READ:
      toggleRead(row);
      break;
    default:
      openPiece(row.path);
      return;
  }
  // The rows stay where they are, so that a wrong touch can be taken back.
  loadPage(page);
  requestUpdate();
}

void LampSortScreen::forgetHome(const std::string& path) {
  std::erase_if(wasOnHome, [&](const auto& was) { return was.first == path; });
}

void LampSortScreen::toggleRead(const Row& row) {
  if (row.state != PieceState::Finished) {
    forgetHome(row.path);
    std::erase(wasResting, row.path);
    if (row.next > 0) wasOnHome.emplace_back(row.path, row.next);
    if (LAMP_SHELF.isResting(row.path)) wasResting.push_back(row.path);
    LAMP_SHELF.finish(row.path);
    return;
  }
  if (holds(dropped, row.path)) {
    LAMP_SHELF.drop(row.path);
    return;
  }
  LAMP_SHELF.unread(row.path);
  if (row.next > 0) return;
  const auto was = std::find_if(wasOnHome.begin(), wasOnHome.end(), [&](const auto& w) { return w.first == row.path; });
  if (was != wasOnHome.end()) {
    if (LAMP_SHELF.nextIsFull()) {
      say(tr(STR_LAMP_HOME_IS_FULL));
    } else {
      LAMP_SHELF.moveTo(row.path, was->second);
    }
  }
  if (holds(wasResting, row.path)) LAMP_SHELF.notNow(row.path);
}

// Nothing else leaves Home for it.
void LampSortScreen::add(const Row& row) {
  if (!Storage.exists(row.path.c_str())) {
    say(tr(STR_LAMP_NOT_ON_CARD));
  } else if (LAMP_SHELF.nextIsFull()) {
    say(tr(STR_LAMP_HOME_IS_FULL));
  } else {
    forgetHome(row.path);
    LAMP_SHELF.readNext(row.path);
  }
}

void LampSortScreen::showHomeMenu(const int place, const Row& row) {
  const LampRect rect{LEFT, ROWS_TOP + place / PARTS * ROW_HEIGHT, WIDTH, ROW_HEIGHT};
  if (row.next == 1) {
    showMenu(place, rect, {StrId::STR_LAMP_OFF_HOME});
  } else {
    showMenu(place, rect, {StrId::STR_LAMP_MOVE_TO_TOP, StrId::STR_LAMP_OFF_HOME});
  }
}

void LampSortScreen::chosen(const int place, const StrId item) {
  const Row row = rows[static_cast<size_t>(place / PARTS)];
  const std::string& path = row.path;
  if (item == StrId::STR_LAMP_MOVE_TO_TOP) {
    LAMP_SHELF.moveToTop(path);
  } else if (row.state != PieceState::Finished && holds(dropped, path)) {
    LAMP_SHELF.drop(path);
  } else {
    // Without the pause Home could offer it again by itself, at once.
    LAMP_SHELF.notNow(path);
  }
  if (tab == Tab::Chosen) {
    loadTab(tab);
  } else {
    loadPage(page);
  }
}

void LampSortScreen::step(const int direction) {
  if (direction < 0 ? page == 0 : page + 1 >= pages()) return;
  loadPage(direction < 0 ? page - 1 : page + 1);
  requestUpdate();
}

void LampSortScreen::swiped(const MappedInputManager::SwipeDir direction) {
  if (direction == MappedInputManager::SwipeDir::Up) step(1);
  if (direction == MappedInputManager::SwipeDir::Down) step(-1);
}

void LampSortScreen::draw(LampPen& pen) {
  pen.label(MIDDLE, 42, label, Align::Center, WIDTH);
  pen.doubleRule(LEFT, RIGHT, 58);
  const std::vector<Tab> all = tabs();
  const int width = WIDTH / static_cast<int>(all.size());
  for (size_t i = 0; i < all.size(); ++i) {
    constexpr int BASELINE = 96;
    constexpr int AIR = 10;
    const int x = LEFT + width * static_cast<int>(i) + width / 2;
    const std::string name = all[i] == Tab::Chosen   ? tr(STR_LAMP_CHOSEN)
                             : all[i] == Tab::Unread ? tr(STR_LAMP_UNREAD_FIRST)
                             : list.isFolder()       ? tr(STR_LAMP_NEWEST_FIRST)
                                                     : tr(STR_LAMP_ALL);
    pen.text(lamptype::META, x, BASELINE, name, Align::Center, width - AIR);
    if (all[i] != tab) continue;
    const int half = std::min(pen.width(lamptype::META, name), width - AIR) / 2;
    pen.across(x - half, x + half, BASELINE + 9, 2);
  }
  if (rows.empty() && tab == Tab::Chosen) {
    int baseline = 366;
    for (const std::string& line : pen.lines(lamptype::BODY, tr(STR_LAMP_NONE_CHOSEN), 340, 3)) {
      pen.text(lamptype::BODY, MIDDLE, baseline, line, Align::Center);
      baseline += 34;
    }
    return;
  }
  pen.label(HOME_X, ROWS_TOP - 12, tr(STR_LAMP_ON_HOME), Align::Center);
  pen.label(READ_X, ROWS_TOP - 12, tr(STR_LAMP_READ), Align::Center);

  const int bottom = ROWS_TOP + static_cast<int>(rows.size()) * ROW_HEIGHT;
  pen.across(LEFT, RIGHT, ROWS_TOP);
  pen.across(LEFT, RIGHT, bottom);
  for (size_t i = 0; i < rows.size(); ++i) {
    const Row& row = rows[i];
    const int top = ROWS_TOP + static_cast<int>(i) * ROW_HEIGHT;
    const int middle = top + ROW_HEIGHT / 2;
    if (i > 0) pen.dotted(LEFT, RIGHT, top);
    drawHome(pen, middle, row.next);
    const bool isDropped = row.state == PieceState::Dropped;
    const auto lines = pen.lines(TITLE_TYPE, row.title, TITLE_RIGHT - TITLE_LEFT, isDropped ? 1 : 2);
    const int cap = LampPen::capHeight(TITLE_TYPE);
    int baseline = middle + (cap - (static_cast<int>(lines.size()) - (isDropped ? 0 : 1)) * TITLE_LINE) / 2;
    for (const std::string& line : lines) {
      pen.text(TITLE_TYPE, TITLE_LEFT, baseline, line);
      baseline += TITLE_LINE;
    }
    if (isDropped) pen.text(lamptype::BYLINE, TITLE_LEFT, baseline, tr(STR_LAMP_DROPPED));
    drawTick(pen, READ_X, middle, row.state == PieceState::Finished);
  }
  pen.text(lamptype::META, MIDDLE, 774, lamplight::pageText(page + 1, std::max<size_t>(pages(), 1)), Align::Center);
}

#endif
