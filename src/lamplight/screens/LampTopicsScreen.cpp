#include "LampTopicsScreen.h"

#if LAMPLIGHT

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "LampContentsScreen.h"
#include "lamplight/LampWords.h"

using Align = LampPen::Align;

namespace {
constexpr int MIDDLE = 240;
constexpr int ROWS_TOP = 122;
constexpr int ROW_HEIGHT = 66;
}  // namespace

LampTopicsScreen::LampTopicsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const uint8_t source)
    : LampScreen("LampTopics", renderer, mappedInput), source(source) {}

void LampTopicsScreen::onEnter() {
  const lamplight::Source& from = LAMP_SHELF.sources()[source];
  std::vector<std::string> found = PieceList::topics(from);
  {
    RenderLock lock;  // The display task draws from these.
    label = from.title;
    topics = std::move(found);
  }
  LampScreen::onEnter();
}

int LampTopicsScreen::placeAt(const int, const int y) const {
  if (y < ROWS_TOP || y >= ROWS_TOP + static_cast<int>(ROWS) * ROW_HEIGHT) return NOWHERE;
  const size_t topic = page * ROWS + static_cast<size_t>((y - ROWS_TOP) / ROW_HEIGHT);
  return topic < topics.size() ? static_cast<int>(topic) : NOWHERE;
}

void LampTopicsScreen::open(const int place) {
  const std::string& topic = topics[static_cast<size_t>(place)];
  auto screen = makeUniqueNoThrow<LampContentsScreen>(renderer, mappedInput, PieceFilter{source, "", "", topic}, topic);
  if (!screen) {
    LOG_ERR("LAMP", "OOM: contents screen");
    return;
  }
  activityManager.pushActivity(std::move(screen));
}

void LampTopicsScreen::step(const int direction) {
  if (direction < 0 ? page == 0 : page + 1 >= pages()) return;
  RenderLock lock;
  page = direction < 0 ? page - 1 : page + 1;
  requestUpdate();
}

void LampTopicsScreen::swiped(const MappedInputManager::SwipeDir direction) {
  if (direction == MappedInputManager::SwipeDir::Up) step(1);
  if (direction == MappedInputManager::SwipeDir::Down) step(-1);
}

void LampTopicsScreen::draw(LampPen& pen) {
  pen.label(MIDDLE, 42, label, Align::Center, WIDTH);
  pen.doubleRule(LEFT, RIGHT, 58);
  pen.text(lamptype::HEADING, MIDDLE, 102, tr(STR_LAMP_TOPICS), Align::Center);
  pen.across(LEFT, RIGHT, ROWS_TOP);
  const size_t first = page * ROWS;
  const size_t end = std::min(topics.size(), first + ROWS);
  for (size_t i = first; i < end; ++i) {
    const int top = ROWS_TOP + static_cast<int>(i - first) * ROW_HEIGHT;
    if (i > first) pen.dotted(LEFT, RIGHT, top);
    pen.text(lamptype::BUTTON, MIDDLE, top + 44, topics[i], Align::Center, WIDTH);
  }
  if (end > first) pen.across(LEFT, RIGHT, ROWS_TOP + static_cast<int>(end - first) * ROW_HEIGHT);
  pen.text(lamptype::META, MIDDLE, 764, lamplight::pageText(page + 1, pages()), Align::Center);
}

#endif
