#include "LampIssuesScreen.h"

#if LAMPLIGHT

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "LampContentsScreen.h"
#include "LampTopicsScreen.h"
#include "lamplight/LampWords.h"

using Align = LampPen::Align;

namespace {
constexpr int MIDDLE = 240;
constexpr LampRect NEWEST_CELL{28, 64, 424, 136};
constexpr int DIVIDER_X = 148;
constexpr int LEAD_X = 166;
constexpr int GRID_TOP = 200;
constexpr int CELL_HEIGHT = 100;
constexpr int FOOT_TOP = 700;
constexpr int FOOT_HEIGHT = 58;
constexpr int PAGE_BASELINE = 786;  // in the middle of the room below the cells
}  // namespace

LampIssuesScreen::LampIssuesScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const uint8_t source)
    : LampScreen("LampIssues", renderer, mappedInput), source(source) {}

void LampIssuesScreen::onEnter() {
  load();
  LampScreen::onEnter();
}

void LampIssuesScreen::load() {
  const lamplight::Source& from = LAMP_SHELF.sources()[source];
  lamplight::Catalog catalog;
  {
    RenderLock lock;  // The display task draws from what is filled here.
    label = from.title;
    if (!catalog.open(from)) return;
    int specials = 0;
    int notes = 0;
    int year = 0;
    for (size_t i = 0; i < catalog.size(); ++i) {
      const lamplight::IssueRef ref = catalog.at(i);
      const std::string_view kind = ref.kind;
      specials += kind == "special";
      notes += kind == "notes";
      if (kind == "special") {
        specialKey = ref.key;
        specialLabel = ref.label;
      }
      if (kind != "issue") continue;
      if (issues.empty()) lead = ref.lead;
      Issue issue{ref.key, *ref.numeral ? ref.numeral : ref.key, ref.label};
      if (ref.year != year) issue.year = year = ref.year;
      issues.push_back(std::move(issue));
    }
    if (specials > 1) {
      specialKey.clear();
      specialLabel = tr(STR_LAMP_SPECIAL);
    }
    if (specials > 0) doors.push_back(Door::Special);
    if (notes > 0) doors.push_back(Door::Notes);
    doors.push_back(Door::Topics);
  }
  markOpen();
}

void LampIssuesScreen::markOpen() {
  const std::vector<std::string> open = LAMP_SHELF.openIssues(source);
  RenderLock lock;
  for (Issue& issue : issues) issue.isOpen = std::find(open.begin(), open.end(), issue.key) != open.end();
}

// Places

const LampIssuesScreen::Issue* LampIssuesScreen::cell(const int index) const {
  const size_t at = 1 + page * GRID + static_cast<size_t>(index);
  return at < issues.size() ? &issues[at] : nullptr;
}

LampRect LampIssuesScreen::cellRect(const int index) {
  const int column = index % COLUMNS;
  const int left = LEFT + WIDTH * column / COLUMNS;
  return {left, GRID_TOP + index / COLUMNS * CELL_HEIGHT, LEFT + WIDTH * (column + 1) / COLUMNS - left, CELL_HEIGHT};
}

LampRect LampIssuesScreen::doorRect(const size_t index) const {
  const int count = static_cast<int>(doors.size());
  const int left = LEFT + WIDTH * static_cast<int>(index) / count;
  return {left, FOOT_TOP, LEFT + WIDTH * static_cast<int>(index + 1) / count - left, FOOT_HEIGHT};
}

int LampIssuesScreen::placeAt(const int x, const int y) const {
  if (!issues.empty() && NEWEST_CELL.contains(x, y)) return NEWEST;
  for (int i = 0; i < GRID; ++i) {
    if (cell(i) && cellRect(i).contains(x, y)) return CELL + i;
  }
  for (size_t i = 0; i < doors.size(); ++i) {
    if (doorRect(i).contains(x, y)) return FOOT + static_cast<int>(i);
  }
  return NOWHERE;
}

void LampIssuesScreen::push(std::unique_ptr<Activity> screen) {
  if (!screen) {
    LOG_ERR("LAMP", "OOM: screen of a source");
    return;
  }
  // What was being read may have been dropped there.
  startActivityForResult(std::move(screen), [this](const ActivityResult&) { markOpen(); });
}

void LampIssuesScreen::show(PieceFilter filter, std::string heading) {
  push(makeUniqueNoThrow<LampContentsScreen>(renderer, mappedInput, std::move(filter), std::move(heading)));
}

void LampIssuesScreen::openDoor(const Door door) {
  switch (door) {
    case Door::Special:
      // One opens as an issue, in the order of its editors. More are one list.
      show({source, specialKey, specialKey.empty() ? "special" : "", ""}, specialLabel);
      break;
    case Door::Notes:
      show({source, "", "notes", ""}, tr(STR_LAMP_NOTES));
      break;
    case Door::Topics:
      push(makeUniqueNoThrow<LampTopicsScreen>(renderer, mappedInput, source));
      break;
  }
}

void LampIssuesScreen::open(const int place) {
  if (place >= FOOT) {
    openDoor(doors[static_cast<size_t>(place - FOOT)]);
    return;
  }
  const Issue& issue = place == NEWEST ? issues.front() : *cell(place - CELL);
  show({source, issue.key, "", ""}, issue.label);
}

void LampIssuesScreen::step(const int direction) {
  if (direction < 0 ? page == 0 : page + 1 >= pages()) return;
  RenderLock lock;
  page = direction < 0 ? page - 1 : page + 1;
  requestUpdate();
}

void LampIssuesScreen::swiped(const MappedInputManager::SwipeDir direction) {
  if (direction == MappedInputManager::SwipeDir::Up) step(1);
  if (direction == MappedInputManager::SwipeDir::Down) step(-1);
}

// Drawing

void LampIssuesScreen::draw(LampPen& pen) {
  pen.label(MIDDLE, 42, label, Align::Center, WIDTH);
  pen.doubleRule(LEFT, RIGHT, 58);
  if (!issues.empty()) {
    pen.text(lamptype::NUMERAL_LEAD, 88, 156, issues.front().numeral, Align::Center);
    if (issues.front().isOpen) pen.node(88, 184, 3);
    pen.down(DIVIDER_X, NEWEST_CELL.y, NEWEST_CELL.bottom());
    // A long lead is set smaller, in three lines, before it loses its end.
    LampType type = lamptype::TITLE_LEAD;
    bool whole = true;
    std::vector<std::string> lines = pen.lines(type, lead, RIGHT - LEAD_X, 2, &whole);
    if (!whole) {
      type = lamptype::TITLE_ROW;
      lines = pen.lines(type, lead, RIGHT - LEAD_X, 3);
    }
    pen.label(LEAD_X, whole ? 100 : 89, tr(STR_LAMP_NEWEST));
    int baseline = whole ? 136 : 121;
    for (const std::string& line : lines) {
      pen.text(type, LEAD_X, baseline, line);
      baseline += whole ? 36 : 32;
    }
    pen.across(LEFT, RIGHT, GRID_TOP);
    pen.node(DIVIDER_X, GRID_TOP, 3);
  }
  for (int i = 0; i < GRID; ++i) {
    const Issue* issue = cell(i);
    if (!issue) break;
    const LampRect rect = cellRect(i);
    const int middle = rect.x + rect.w / 2;
    pen.text(lamptype::NUMERAL_ISSUE, middle, rect.y + 54, issue->numeral, Align::Center);
    // The mark stands below the numeral, or before the year when there is one.
    int mark = middle;
    if (issue->year > 0) {
      const std::string year = std::to_string(issue->year);
      pen.text(lamptype::META, middle, rect.y + 84, year, Align::Center);
      mark -= pen.width(lamptype::META, year) / 2 + 9;
    }
    if (issue->isOpen) pen.node(mark, rect.y + 76, 3);
  }
  pen.across(LEFT, RIGHT, FOOT_TOP);
  pen.across(LEFT, RIGHT, FOOT_TOP + FOOT_HEIGHT);
  for (size_t i = 0; i < doors.size(); ++i) {
    static constexpr StrId NAMES[] = {StrId::STR_LAMP_SPECIAL, StrId::STR_LAMP_NOTES, StrId::STR_LAMP_TOPICS};
    const LampRect rect = doorRect(i);
    if (i > 0) {
      pen.down(rect.x, rect.y, rect.bottom());
      pen.node(rect.x, rect.y, 3);
      pen.node(rect.x, rect.bottom(), 3);
    }
    pen.text(lamptype::TITLE_CONTENTS, rect.x + rect.w / 2, 738, I18N.get(NAMES[static_cast<size_t>(doors[i])]),
             Align::Center);
  }
  pen.text(lamptype::META, MIDDLE, PAGE_BASELINE, lamplight::pageText(page + 1, pages()), Align::Center);
}

#endif
