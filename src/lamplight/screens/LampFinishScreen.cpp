#include "LampFinishScreen.h"

#if LAMPLIGHT

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>

#include <algorithm>

#include "ClippingStore.h"
#include "LampQrScreen.h"
#include "lamplight/Finish.h"
#include "lamplight/LampWords.h"

using Align = LampPen::Align;
using lamplight::FinishLayout;

namespace {
constexpr int MIDDLE = 240;
constexpr int KEPT_FIRST = 304;
constexpr int KEPT_LINE = 34;
constexpr size_t KEPT_LINES = 3;
constexpr int KEPT_X = 44;  // beside the bar that marks a passage
constexpr LampRect NEXT_ROW{28, 526, 424, 88};
constexpr LampRect PRIMARY_BUTTON{28, 634, 424, 68};
constexpr LampRect CLOSE_AREA{28, 716, 424, 68};
constexpr PieceRow::Style ROW{lamptype::TITLE_LEAD, 36, 63, 116, 452};
}  // namespace

void LampFinishScreen::onEnter() {
  LampPiece piece;
  const bool described = LAMP_SHELF.describe(path, piece);
  LampHome home;
  LAMP_SHELF.loadHome(home, false);
  if (home.next.empty() && home.open) home.next.push_back(std::move(*home.open));
  std::unique_ptr<PieceRow> row;
  if (!home.next.empty()) row = makeUniqueNoThrow<PieceRow>(PieceRow::of(home.next.front(), false));
  {
    RenderLock lock;  // The display task draws from these.
    if (described) title = piece.title;
    next = std::move(row);
  }
  loadPassages();
  LampScreen::onEnter();
}

void LampFinishScreen::loadPassages() {
  constexpr size_t ENOUGH_TEXT = 600;  // bytes; more never fits in the lines
  RenderLock lock;
  LampPen pen(renderer);
  passages.clear();
  int baseline = KEPT_FIRST;
  const size_t count = CLIPPINGS.clippingCount();
  for (const size_t index :
       lamplight::newestPassages(count, KEPT_MAX, [](const size_t i) { return CLIPPINGS.clippingAt(i)->timestamp; })) {
    std::string text;
    if (!CLIPPINGS.readClippingText(index, text)) LOG_ERR("LAMP", "Passage %u is not readable", (unsigned)index);
    if (text.size() > ENOUGH_TEXT) {
      text.resize(static_cast<size_t>(utf8SafeTruncateBuffer(text.data(), static_cast<int>(ENOUGH_TEXT))));
    }
    Passage passage{index, pen.lines(lamptype::BODY, text, RIGHT - KEPT_X, KEPT_LINES), baseline};
    if (passage.lines.empty()) continue;
    baseline += static_cast<int>(passage.lines.size()) * KEPT_LINE;
    passages.push_back(std::move(passage));
  }
  // The room between two passages is what their lines leave, at most half a line.
  const int last = baseline - KEPT_LINE;
  const int spare = std::min(KEPT_LINE / 2, KEPT_FIRST + 5 * KEPT_LINE - last);
  if (passages.size() > 1) passages.back().top += spare;
  more = count > passages.size() ? lamplight::counted(tr(STR_LAMP_MORE_KEPT), count - passages.size()) : "";
  shift = FinishLayout::shift(passages.empty() ? 0 : last + (passages.size() > 1 ? spare : 0), next != nullptr);
  if (selected != NOWHERE && !exists(selected)) selected = NOWHERE;
}

// Places

bool LampFinishScreen::exists(const int place) const {
  if (place < NEXT) return place >= KEPT && static_cast<size_t>(place) < passages.size();
  return place == NEXT ? next != nullptr : place == CLOSE;
}

LampRect LampFinishScreen::rectOf(const int place) const {
  if (place == NEXT) return PRIMARY_BUTTON;
  if (place == CLOSE) return CLOSE_AREA;
  const Passage& passage = passages[static_cast<size_t>(place)];
  return {LEFT - 8, shift + passage.top - 28, WIDTH + 16, static_cast<int>(passage.lines.size()) * KEPT_LINE + 4};
}

int LampFinishScreen::placeAt(const int x, const int y) const {
  if (next && NEXT_ROW.contains(x, y)) return NEXT;
  for (int place = KEPT; place <= CLOSE; ++place) {
    if (exists(place) && rectOf(place).contains(x, y)) return place;
  }
  return NOWHERE;
}

void LampFinishScreen::open(const int place) {
  if (place == CLOSE) {
    activityManager.goHome();
  } else if (place == NEXT) {
    activityManager.goToReader(next->path);
  } else if (const Clipping* kept = CLIPPINGS.clippingAt(passages[static_cast<size_t>(place)].index)) {
    ProgressChangeResult page;
    page.spineIndex = kept->spineIndex;
    page.page = kept->startPage;
    page.hasVisibleTextOffset = kept->startOffset != UINT32_MAX;
    page.visibleTextOffset = kept->startOffset;
    setResult(std::move(page));
    finish();
  }
}

void LampFinishScreen::hold(const int place) {
  if (place < NEXT) showMenu(place, rectOf(place), {StrId::STR_LAMP_SHOW_QR, StrId::STR_LAMP_REMOVE});
}

void LampFinishScreen::chosen(const int place, const StrId item) {
  const size_t index = passages[static_cast<size_t>(place)].index;
  if (item == StrId::STR_LAMP_SHOW_QR) {
    showQr(index);
  } else if (item == StrId::STR_LAMP_REMOVE) {
    // "Keep it" takes the place of "Remove", so that a second touch by accident removes nothing.
    showMenu(place, rectOf(place), {StrId::STR_LAMP_REMOVE_FOR_GOOD, StrId::STR_LAMP_KEEP_IT});
  } else if (item == StrId::STR_LAMP_REMOVE_FOR_GOOD) {
    {
      RenderLock lock;
      CLIPPINGS.removeClippingAt(index);
    }
    loadPassages();
  }
}

void LampFinishScreen::showQr(const size_t index) {
  auto screen = LampQrScreen::ofPassage(renderer, mappedInput, index);
  if (screen) startActivityForResult(std::move(screen), [this](const ActivityResult&) { requestUpdate(); });
}

// The first press selects what most readers want next; a press back from there climbs to the
// passages, and above them is the last page.
void LampFinishScreen::step(const int direction) {
  int place = selected;
  do {
    if (place == NOWHERE) {
      if (direction < 0) return back();
      place = NEXT;
    } else {
      place += direction;
    }
    if (place > CLOSE) return;
    if (place < KEPT) return back();
  } while (!exists(place));
  RenderLock lock;
  selected = place;
  requestUpdate();
}

void LampFinishScreen::confirm() {
  if (selected != NOWHERE) open(selected);
}

// Drawing

void LampFinishScreen::draw(LampPen& pen) {
  pen.doubleRule(LEFT, RIGHT, 44);
  pen.text(lamptype::HEADING_FINISH, MIDDLE, shift + 114, tr(STR_LAMP_FINIS), Align::Center);
  pen.text(lamptype::STANDFIRST, MIDDLE, shift + 148, title, Align::Center, WIDTH);
  pen.ornament(lamplight::SPRIG_96, MIDDLE, shift + 192);

  if (!passages.empty()) {
    pen.across(LEFT, RIGHT, shift + 232);
    pen.label(LEFT, shift + 264, tr(STR_LAMP_KEPT));
    pen.text(lamptype::META, RIGHT, shift + 264, more, Align::Right);
  }
  for (const Passage& passage : passages) {
    int baseline = shift + passage.top;
    pen.fill({LEFT, baseline - 22, 3, static_cast<int>(passage.lines.size() - 1) * KEPT_LINE + 26});
    for (const std::string& line : passage.lines) {
      pen.text(lamptype::BODY, KEPT_X, baseline, line);
      baseline += KEPT_LINE;
    }
  }

  if (next) {
    pen.across(LEFT, RIGHT, FinishLayout::NEXT_TOP);
    pen.label(LEFT, 513, tr(STR_LAMP_NEXT));
    next->draw(pen, NEXT_ROW, ROW);
    pen.fill(PRIMARY_BUTTON);
    pen.text(lamptype::BUTTON, MIDDLE, 678, tr(STR_LAMP_READ_NOW), Align::Center, WIDTH - 32, false);
  }
  pen.text(lamptype::BUTTON, MIDDLE, 756, tr(STR_LAMP_CLOSE), Align::Center, WIDTH);

  if (selected != NOWHERE) {
    const LampRect rect = rectOf(selected);
    pen.frame({rect.x - 6, rect.y - 6, rect.w + 12, rect.h + 12}, 2);
  }
}

#endif
