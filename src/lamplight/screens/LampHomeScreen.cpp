#include "LampHomeScreen.h"

#if LAMPLIGHT

#include <GfxRenderer.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <memory>

#include "LampContentsScreen.h"
#include "LampIssuesScreen.h"
#include "lamplight/LampWords.h"
#include "lamplight/TitleLines.h"

using Align = LampPen::Align;

namespace {
constexpr LampRect FRAME{16, 52, 448, 732};
constexpr LampRect CONTINUE_CELL{16, 52, 448, 350};
constexpr LampRect SETTINGS_AREA{344, 0, 136, 56};
constexpr int NEXT_TOP = 402;
constexpr int ROWS_TOP = 440;
constexpr int ROW_HEIGHT = 84;
constexpr int SOURCES_TOP = 696;
constexpr int DIVIDER_X = 98;
constexpr int MARGIN = 36;  // of the text inside the frame
constexpr int MIDDLE = 240;
constexpr int TEXT_WIDTH = 408;
constexpr PieceRow::Style ROW{lamptype::TITLE_ROW, 32, 57, 116, 456};

// The title is never cut on Home while a smaller size still holds it.
struct TitleSize {
  LampType type;
  int line;
  size_t lines;
};
constexpr TitleSize TITLE_SIZES[] = {
    {lamptype::TITLE_HOME, 48, 3},
    {{lamptype::DISPLAY_CUT, 20}, 40, 4},
    {lamptype::TITLE_LEAD, 34, 6},
};
constexpr int TITLE_TOP = 136;
constexpr int TITLE_MIDDLE = 178;
constexpr int ORNAMENT_Y = 300;
constexpr int LAST_BASELINE = 332;  // above the folio rule

bool firstSinceStart = true;

// Two lines of the standfirst. When it is longer, a sentence that ends inside them is a better end than an ellipsis.
std::vector<std::string> standfirstLines(LampPen& pen, const std::string& text) {
  bool whole = true;
  std::vector<std::string> lines = pen.lines(lamptype::STANDFIRST, text, TEXT_WIDTH, 2, &whole);
  const std::vector<size_t> ends = whole ? std::vector<size_t>{} : lamplight::sentenceEnds(text);
  for (auto end = ends.rbegin(); end != ends.rend(); ++end) {
    std::vector<std::string> sentences = pen.lines(lamptype::STANDFIRST, text.substr(0, *end), TEXT_WIDTH, 2, &whole);
    if (whole) return sentences;
  }
  return lines;
}
}  // namespace

LampHomeScreen::LampHomeScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const bool clean)
    : LampScreen("LampHome", renderer, mappedInput) {
  // The panel may still show the sleep screen, or a page in gray.
  if (clean || firstSinceStart) cleanNext();
  firstSinceStart = false;
}

void LampHomeScreen::onEnter() {
  load();
  LampScreen::onEnter();
}

void LampHomeScreen::onExit() {
  cover.wait();
  LampScreen::onExit();
}

void LampHomeScreen::loop() {
  if (cover.made()) {
    RenderLock lock;
    cover.look();
    if (cover.there()) requestUpdate();
  }
  LampScreen::loop();
  if (stale && !boxOpen()) {
    stale = false;
    load(/*readerKnows=*/true);
  }
}

void LampHomeScreen::load(const bool readerKnows) {
  LampHome home;
  LAMP_SHELF.loadHome(home);
  const LampPiece* first = home.open ? home.open.get() : home.next.empty() ? nullptr : &home.next.front();
  cover.find(first ? first->path : "");
  {
    RenderLock lock;
    isOpen = home.open != nullptr;
    hasLead = first != nullptr;
    cover.look();
    lead = isOpen ? std::move(*home.open) : hasLead ? std::move(home.next.front()) : LampPiece{};
    if (hasLead && !isOpen) home.next.erase(home.next.begin());
    leadFrom = lead.source == LampPiece::NO_SOURCE ? lead.author : LAMP_SHELF.sources()[lead.source].title;
    leadTime.clear();
    if (hasLead && lead.words > 0) {
      const lamplight::TimeLeft left = LAMP_SHELF.timeLeft(lead);
      const auto length = lamplight::lengthOf(left);
      leadTime = isOpen ? lamplight::timeLeftText(left) : length.number + " " + length.unit;
    }
    next.clear();
    for (const LampPiece& piece : home.next) next.push_back(PieceRow::of(piece, false));
    cells.clear();
    for (const LampSourceCell& cell : home.cells) {
      const auto& source = LAMP_SHELF.sources()[cell.source];
      std::string count = cell.fresh > 0                   ? lamplight::counted(tr(STR_LAMP_FRESH), cell.fresh)
                          : cell.issues && cell.total == 1 ? std::string(tr(STR_LAMP_ONE_ISSUE))
                          : cell.issues                    ? lamplight::counted(tr(STR_LAMP_ISSUES), cell.total)
                                                           : lamplight::counted(tr(STR_LAMP_HERE), cell.total);
      cells.push_back({cell, source.shortTitle, std::move(count)});
    }
    date = lamplight::dayText(LampShelf::today());
    uint16_t percent = 100;
    batteryLow = powerManager.readBatteryPercentage(percent) && percent < 20;
    if (selected != NOWHERE && !exists(selected)) selected = NOWHERE;
  }
  if (!home.unopened.empty()) {
    const bool onCard = Storage.exists(home.unopened.c_str());
    say(onCard ? tr(STR_LAMP_NOT_READABLE) : tr(STR_LAMP_NOT_ON_CARD));
  } else if (home.lostOne && !readerKnows) {
    say(tr(STR_LAMP_MISSING_FILE));
  }
}

// Places

bool LampHomeScreen::exists(const int place) const {
  if (place == CONTINUE) return hasLead;
  if (place >= NEXT && place < SOURCES) return static_cast<size_t>(place - NEXT) < next.size();
  if (place >= SOURCES && place < SETTINGS_WORD) return static_cast<size_t>(place - SOURCES) < cells.size();
  return place == SETTINGS_WORD;
}

LampRect LampHomeScreen::rectOf(const int place, const size_t cells) {
  if (place == CONTINUE) return CONTINUE_CELL;
  if (place == SETTINGS_WORD) return SETTINGS_AREA;
  if (place < SOURCES) return {FRAME.x, ROWS_TOP + (place - NEXT) * ROW_HEIGHT, FRAME.w, ROW_HEIGHT};
  const int count = std::max(1, static_cast<int>(cells));
  const int left = FRAME.x + FRAME.w * (place - SOURCES) / count;
  const int right = FRAME.x + FRAME.w * (place - SOURCES + 1) / count;
  return {left, SOURCES_TOP, right - left, FRAME.bottom() - SOURCES_TOP};
}

int LampHomeScreen::placeAt(const int x, const int y) const {
  for (int place = CONTINUE; place <= SETTINGS_WORD; ++place) {
    if (exists(place) && rectOf(place, cells.size()).contains(x, y)) return place;
  }
  return NOWHERE;
}

void LampHomeScreen::open(const int place) {
  if (place == CONTINUE) {
    stale = !openPiece(lead.path);
  } else if (place < SOURCES) {
    stale = !openPiece(next[static_cast<size_t>(place - NEXT)].path);
  } else if (place == SETTINGS_WORD) {
    activityManager.goToSettings();
  } else {
    const LampSourceCell cell = cells[static_cast<size_t>(place - SOURCES)].source;
    std::unique_ptr<Activity> screen;
    if (cell.issues) {
      screen = makeUniqueNoThrow<LampIssuesScreen>(renderer, mappedInput, cell.source);
    } else {
      screen = makeUniqueNoThrow<LampContentsScreen>(renderer, mappedInput, PieceFilter{cell.source}, "");
    }
    if (!screen) {
      LOG_ERR("LAMP", "OOM: screen of a source");
      return;
    }
    // What was dropped or put next there shows here.
    startActivityForResult(std::move(screen), [this](const ActivityResult&) { load(); });
  }
}

void LampHomeScreen::hold(const int place) {
  if (place < NEXT || place >= SOURCES) return;
  showMenu(place, rectOf(place, cells.size()), {StrId::STR_LAMP_MOVE_TO_TOP, StrId::STR_LAMP_NOT_NOW});
}

void LampHomeScreen::chosen(const int place, const StrId item) {
  const std::string path = next[static_cast<size_t>(place - NEXT)].path;
  if (item == StrId::STR_LAMP_MOVE_TO_TOP) {
    LAMP_SHELF.moveToTop(path);
  } else {
    LAMP_SHELF.notNow(path);
  }
  load();
}

void LampHomeScreen::step(const int direction) {
  int place = selected;
  do {
    place = place == NOWHERE ? (direction > 0 ? CONTINUE : SETTINGS_WORD - 1) : place + direction;
    if (place < CONTINUE || place >= SETTINGS_WORD) return;
  } while (!exists(place));
  RenderLock lock;
  selected = place;
  requestUpdate();
}

void LampHomeScreen::confirm() {
  if (selected != NOWHERE) open(selected);
}

// Drawing

void LampHomeScreen::draw(LampPen& pen) {
  drawHeader(pen);
  pen.frame(FRAME);
  pen.across(FRAME.x, FRAME.right(), NEXT_TOP);
  pen.across(FRAME.x, FRAME.right(), SOURCES_TOP);
  drawContinue(pen);
  drawNext(pen);
  drawSources(pen);
  if (selected != NOWHERE) {
    const LampRect rect = rectOf(selected, cells.size());
    pen.frame({rect.x + 4, rect.y + 4, rect.w - 8, rect.h - 8}, 2);
  }
}

void LampHomeScreen::drawHeader(LampPen& pen) const {
  constexpr int BASELINE = 36;
  constexpr int DATE_X = 18;
  constexpr int SETTINGS_RIGHT = 462;
  const std::string settings = tr(STR_SETTINGS_TITLE);
  pen.text(lamptype::META, DATE_X, BASELINE, date);
  pen.text(lamptype::META, SETTINGS_RIGHT, BASELINE, settings, Align::Right);
  if (batteryLow) {
    const int from = DATE_X + pen.width(lamptype::META, date);
    const int to = SETTINGS_RIGHT - pen.width(lamptype::META, settings);
    pen.text(lamptype::META, (from + to) / 2, BASELINE, tr(STR_LAMP_BATTERY_LOW), Align::Center);
  }
}

void LampHomeScreen::drawContinue(LampPen& pen) const {
  if (!hasLead) {
    pen.ornament(lamplight::LAMP_73, MIDDLE, 180);
    int baseline = 270;
    for (const std::string& line : pen.lines(lamptype::BODY, tr(STR_LAMP_EMPTY_HOME), TEXT_WIDTH, 3)) {
      pen.text(lamptype::BODY, MIDDLE, baseline, line, Align::Center);
      baseline += 34;
    }
    return;
  }
  pen.label(MIDDLE, 84, isOpen ? tr(STR_LAMP_CONTINUE) : tr(STR_LAMP_READ_NOW), Align::Center);

  drawLeadFoot(pen);
  if (cover.there() && drawCover(pen)) return;

  std::vector<std::string> title;
  const TitleSize* size = TITLE_SIZES;
  for (const TitleSize& smaller : TITLE_SIZES) {
    size = &smaller;
    bool whole = true;
    title = pen.lines(size->type, lead.title, TEXT_WIDTH, size->lines, &whole);
    if (whole) break;
  }
  std::vector<std::string> standfirst = standfirstLines(pen, lead.standfirst);
  const int titleHeight = (static_cast<int>(title.size()) - 1) * size->line;
  int standfirstHeight = standfirst.empty() ? 0 : 40 + (static_cast<int>(standfirst.size()) - 1) * 30;
  if (TITLE_TOP + titleHeight + standfirstHeight > LAST_BASELINE) {
    standfirst.clear();
    standfirstHeight = 0;
  }
  // A long title starts below the label. A short one hangs in the middle, above the lamp.
  const int cap = LampPen::capHeight(size->type);
  int baseline = std::max(TITLE_TOP, TITLE_MIDDLE + (cap - titleHeight - standfirstHeight) / 2);
  for (const std::string& line : title) {
    pen.text(size->type, MIDDLE, baseline, line, Align::Center);
    baseline += size->line;
  }
  baseline += 40 - size->line;
  for (const std::string& line : standfirst) {
    pen.text(lamptype::STANDFIRST, MIDDLE, baseline, line, Align::Center);
    baseline += 30;
  }
  if (title.size() < 3 && size == TITLE_SIZES) pen.ornament(lamplight::LAMP_73, MIDDLE, ORNAMENT_Y);
}

// The title above the cover. False when it is too long for that: then it stays as it is, and
// the cover gives way as the ornament does.
bool LampHomeScreen::drawCover(LampPen& pen) const {
  struct Fit {
    TitleSize title;
    int baseline;
    int cover;
  };
  static constexpr Fit FITS[] = {
      {{lamptype::TITLE_HOME, 0, 1}, 136, 154},
      {{{lamptype::DISPLAY_CUT, 20}, 0, 1}, 136, 154},
      {{{lamptype::DISPLAY_CUT, 16}, 0, 1}, 136, 154},
      {{{lamptype::DISPLAY_CUT, 16}, 36, 2}, 115, 164},
  };
  for (const Fit& fit : FITS) {
    bool whole = true;
    const auto title = pen.lines(fit.title.type, lead.title, TEXT_WIDTH, fit.title.lines, &whole);
    if (!whole) continue;
    int baseline = fit.baseline;
    for (const std::string& line : title) {
      pen.text(fit.title.type, MIDDLE, baseline, line, Align::Center);
      baseline += fit.title.line;
    }
    cover.draw(renderer, MIDDLE, fit.cover, TEXT_WIDTH);
    return true;
  }
  return false;
}

void LampHomeScreen::drawLeadFoot(LampPen& pen) const {
  constexpr int RULE_Y = 354;
  constexpr int META_BASELINE = 383;
  constexpr int RIGHT_EDGE = 444;
  pen.across(MARGIN, RIGHT_EDGE, RULE_Y);
  const float read = isOpen ? std::clamp(lead.progress, 0.0f, 1.0f) : 0.0f;
  if (read > 0) {
    const int length = std::max(3, static_cast<int>(static_cast<float>(RIGHT_EDGE - MARGIN) * read));
    pen.across(MARGIN, MARGIN + length, RULE_Y - 1, 3);
  }
  pen.text(lamptype::META, RIGHT_EDGE, META_BASELINE, leadTime, Align::Right);
  const int room = RIGHT_EDGE - MARGIN - pen.width(lamptype::META, leadTime) - 16;
  pen.text(lamptype::META, MARGIN, META_BASELINE, leadFrom, Align::Left, room);
}

void LampHomeScreen::drawNext(LampPen& pen) const {
  pen.label(ROW.titleX, 431, tr(STR_LAMP_NEXT));
  if (next.empty()) return;
  pen.across(FRAME.x, FRAME.right(), ROWS_TOP);
  pen.down(DIVIDER_X, ROWS_TOP, SOURCES_TOP);
  pen.node(DIVIDER_X, ROWS_TOP, 3);
  pen.node(DIVIDER_X, SOURCES_TOP, 3);
  for (size_t i = 0; i < next.size(); ++i) {
    const LampRect row = rectOf(NEXT + static_cast<int>(i), cells.size());
    if (i > 0) pen.dotted(DIVIDER_X + 3, row.right(), row.y);
    if (i > 0) pen.dotted(row.x + 1, DIVIDER_X, row.y);
    next[i].draw(pen, row, ROW);
  }
}

void LampHomeScreen::drawSources(LampPen& pen) const {
  constexpr int AIR = 12;
  constexpr uint8_t SMALLEST = 12;
  // One size for all of them, small enough for the longest name. On a card without fonts they are wider.
  LampType name = lamptype::TITLE_CONTENTS;
  const auto allFit = [&] {
    for (size_t i = 0; i < cells.size(); ++i) {
      const int room = rectOf(SOURCES + static_cast<int>(i), cells.size()).w - AIR;
      if (pen.width(name, cells[i].name) > room) return false;
    }
    return true;
  };
  while (name.points > SMALLEST && !allFit()) --name.points;
  for (size_t i = 0; i < cells.size(); ++i) {
    const LampRect cell = rectOf(SOURCES + static_cast<int>(i), cells.size());
    const int middle = cell.x + cell.w / 2;
    if (i > 0) {
      pen.down(cell.x, cell.y, cell.bottom());
      pen.node(cell.x, cell.y, 3);
      pen.node(cell.x, cell.bottom() - 1, 3);
    }
    pen.text(name, middle, 735, cells[i].name, Align::Center, cell.w - AIR);
    pen.text(lamptype::META, middle, 763, cells[i].count, Align::Center, cell.w - AIR);
  }
}

#endif
