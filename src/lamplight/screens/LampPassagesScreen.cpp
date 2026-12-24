#include "LampPassagesScreen.h"

#if LAMPLIGHT

#include <I18n.h>
#include <Logging.h>
#include <Utf8.h>

#include <algorithm>
#include <numeric>
#include <tuple>

#include "ClippingStore.h"
#include "LampQrScreen.h"
#include "lamplight/LampWords.h"

using Align = LampPen::Align;
using SwipeDir = MappedInputManager::SwipeDir;

namespace {
constexpr int MIDDLE = 240;
constexpr int ROWS_TOP = 122;
constexpr int ROW_HEIGHT = 154;
constexpr int TEXT_X = 44;  // beside the bar that marks a passage
constexpr int LINE = 34;
constexpr size_t TEXT_LINES = 3;
constexpr LampRect BOOKMARKS_AREA{300, 740, 180, 56};

LampRect rowRect(const int row) { return {28, ROWS_TOP + row * ROW_HEIGHT, 424, ROW_HEIGHT}; }
}  // namespace

void LampPassagesScreen::onEnter() {
  {
    RenderLock lock;
    sort();
  }
  loadPage(0);
  LampScreen::onEnter();
}

void LampPassagesScreen::sort() {
  order.resize(CLIPPINGS.clippingCount());
  std::iota(order.begin(), order.end(), size_t{0});
  const auto place = [](const size_t i) {
    const Clipping& kept = *CLIPPINGS.clippingAt(i);
    return std::tuple(kept.spineIndex, kept.startOffset, kept.startPage, kept.startWordIndex);
  };
  std::sort(order.begin(), order.end(), [&place](const size_t a, const size_t b) { return place(a) < place(b); });
}

void LampPassagesScreen::loadPage(const size_t wanted) {
  constexpr size_t ENOUGH_TEXT = 600;  // bytes; more never fits in the lines
  RenderLock lock;
  LampPen pen(renderer);
  page = std::min(wanted, pages() > 0 ? pages() - 1 : 0);
  rows.clear();
  for (size_t i = page * ROWS; i < std::min(order.size(), (page + 1) * ROWS); ++i) {
    std::string text;
    if (!CLIPPINGS.readClippingText(order[i], text)) LOG_ERR("LAMP", "Passage %u is not readable", (unsigned)order[i]);
    if (text.size() > ENOUGH_TEXT) {
      text.resize(static_cast<size_t>(utf8SafeTruncateBuffer(text.data(), static_cast<int>(ENOUGH_TEXT))));
    }
    rows.push_back({order[i], pen.lines(lamptype::BODY, text, RIGHT - TEXT_X, TEXT_LINES),
                    CLIPPINGS.clippingAt(order[i])->chapterTitle});
  }
}

int LampPassagesScreen::placeAt(const int x, const int y) const {
  if (hasBookmarks && BOOKMARKS_AREA.contains(x, y)) return BOOKMARKS;
  const int row = y < ROWS_TOP ? NOWHERE : (y - ROWS_TOP) / ROW_HEIGHT;
  return row >= 0 && static_cast<size_t>(row) < rows.size() ? row : NOWHERE;
}

void LampPassagesScreen::open(const int place) {
  if (place == BOOKMARKS) {
    setResult(MenuResult{});
    finish();
    return;
  }
  const Clipping* kept = CLIPPINGS.clippingAt(rows[static_cast<size_t>(place)].index);
  if (!kept) return;
  ProgressChangeResult there;
  there.spineIndex = kept->spineIndex;
  there.page = kept->startPage;
  there.hasVisibleTextOffset = kept->startOffset != UINT32_MAX;
  there.visibleTextOffset = kept->startOffset;
  setResult(std::move(there));
  finish();
}

void LampPassagesScreen::hold(const int place) {
  if (place != BOOKMARKS) showMenu(place, rowRect(place), {StrId::STR_LAMP_SHOW_QR, StrId::STR_LAMP_REMOVE});
}

void LampPassagesScreen::chosen(const int place, const StrId item) {
  const size_t index = rows[static_cast<size_t>(place)].index;
  if (item == StrId::STR_LAMP_SHOW_QR) {
    auto screen = LampQrScreen::ofPassage(renderer, mappedInput, index);
    if (screen) startActivityForResult(std::move(screen), [this](const ActivityResult&) { requestUpdate(); });
  } else if (item == StrId::STR_LAMP_REMOVE) {
    // "Keep it" takes the place of "Remove", so that a second touch by accident removes nothing.
    showMenu(place, rowRect(place), {StrId::STR_LAMP_REMOVE_FOR_GOOD, StrId::STR_LAMP_KEEP_IT});
  } else if (item == StrId::STR_LAMP_REMOVE_FOR_GOOD) {
    bool removed = false;
    {
      RenderLock lock;
      removed = CLIPPINGS.removeClippingAt(index);
      if (!removed) lamplight::saves::said();
      sort();
    }
    loadPage(page);
    // It is still in the list. Without a word that would look like a touch that missed.
    if (!removed) say(tr(STR_LAMP_NOT_SAVED));
  }
}

void LampPassagesScreen::step(const int direction) {
  if (direction < 0 ? page == 0 : page + 1 >= pages()) return;
  loadPage(direction < 0 ? page - 1 : page + 1);
  requestUpdate();
}

void LampPassagesScreen::swiped(const SwipeDir direction) {
  if (direction == SwipeDir::Up) step(1);
  if (direction == SwipeDir::Down) step(-1);
}

void LampPassagesScreen::draw(LampPen& pen) {
  pen.label(MIDDLE, 42, bookTitle, Align::Center, WIDTH);
  pen.doubleRule(LEFT, RIGHT, 58);
  pen.text(lamptype::HEADING, MIDDLE, 102, tr(STR_LAMP_PASSAGES), Align::Center, WIDTH);
  if (hasBookmarks) pen.text(lamptype::BUTTON_SMALL, RIGHT, 772, tr(STR_LAMP_BOOKMARKS), Align::Right);
  if (rows.empty()) {
    int baseline = 366;
    for (const std::string& line : pen.lines(lamptype::BODY, tr(STR_LAMP_NO_PASSAGES), 340, 3)) {
      pen.text(lamptype::BODY, MIDDLE, baseline, line, Align::Center);
      baseline += LINE;
    }
    return;
  }

  pen.across(LEFT, RIGHT, ROWS_TOP);
  for (size_t i = 0; i < rows.size(); ++i) {
    const LampRect row = rowRect(static_cast<int>(i));
    if (i > 0) pen.dotted(LEFT, RIGHT, row.y);
    int baseline = row.y + 37;
    pen.fill({LEFT, baseline - 22, 3, static_cast<int>(rows[i].lines.size() - 1) * LINE + 26});
    for (const std::string& line : rows[i].lines) {
      pen.text(lamptype::BODY, TEXT_X, baseline, line);
      baseline += LINE;
    }
    pen.text(lamptype::META, TEXT_X, baseline - 3, rows[i].chapter, Align::Left, RIGHT - TEXT_X);
  }
  pen.across(LEFT, RIGHT, rowRect(static_cast<int>(rows.size()) - 1).bottom());
  pen.text(lamptype::META, MIDDLE, 772, lamplight::pageText(page + 1, pages()), Align::Center);
}

#endif
