#include "LampScreen.h"

#if LAMPLIGHT

#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Xtc.h>

#include "HapticFeedback.h"
#include "LampShelf.h"

using Button = MappedInputManager::Button;
using SwipeDir = MappedInputManager::SwipeDir;

namespace {
// Whether the start of the file makes sense. A copy that was cut off fails here.
bool isReadable(const std::string& path) {
  if (FsHelpers::hasXtcExtension(path)) return Xtc(path, "/.crosspoint").load();
  std::string title;
  std::string author;
  return Epub(path, "/.crosspoint").loadMetadata(title, author);
}
}  // namespace

void LampScreen::onEnter() {
  Activity::onEnter();
  {
    RenderLock lock;
    orientationBelow = renderer.getOrientation();
    renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  }
  requestUpdate();
}

void LampScreen::onExit() {
  Activity::onExit();
  renderer.setOrientation(orientationBelow);
}

void LampScreen::loop() {
  if (!shown.load(std::memory_order_acquire)) return;
  if (saveNotice.look() || saveNotice.over(millis())) requestUpdate();
  if (boxOpen()) {
    if (boxInput()) requestUpdate();
    return;
  }
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenLongPress(x, y)) {
    const int place = placeAt(x, y);
    if (place == NOWHERE) return;
    hold(place);
    haptic_feedback::touchAction(boxOpen());
    if (!boxOpen()) open(place);
    return;
  }
  if (mappedInput.wasScreenTapped(x, y)) {
    const int place = placeAt(x, y);
    if (place == NOWHERE) return;
    haptic_feedback::touchAction();
    open(place);
    return;
  }
  const SwipeDir swipe = mappedInput.wasSwipe();
  if (swipe == SwipeDir::Right || mappedInput.wasReleased(Button::Back)) {
    back();
  } else if (swipe != SwipeDir::None) {
    swiped(swipe);
  } else if (mappedInput.wasReleased(Button::Confirm) || mappedInput.wasPowerSingleClick()) {
    confirm();
  } else if (mappedInput.wasReleased(Button::NavNext)) {
    step(1);
  } else if (mappedInput.wasReleased(Button::NavPrevious)) {
    step(-1);
  }
}

void LampScreen::render(RenderLock&&) {
  saveNotice.frame();
  renderer.clearScreen();
  LampPen pen(renderer);
  draw(pen);
  drawBox(pen);
  // A menu or a sentence comes first. The note then gets its whole time.
  saveNotice.look();
  const bool note = saveNotice.draws(!boxOpen(), millis());
  if (note) pen.footNote(tr(STR_LAMP_NOT_SAVED));
  shown.store(true, std::memory_order_release);
  renderer.displayBuffer(refresh);
  if (note) saveNotice.shown(millis());
  refresh = HalDisplay::FAST_REFRESH;
}

void LampScreen::showMenu(const int place, const LampRect& rect, const std::initializer_list<StrId> items) {
  RenderLock lock;
  menu = items;
  menuPlace = place;
  const int height = static_cast<int>(items.size()) * ITEM_HEIGHT;
  menuTop = rect.bottom() + height + 8 <= renderer.getScreenHeight() ? rect.bottom() : rect.y - height;
  requestUpdate();
}

void LampScreen::say(std::string text) {
  RenderLock lock;
  sentence = std::move(text);
  requestUpdate();
}

bool LampScreen::openPiece(const std::string& path) {
  const bool onCard = Storage.exists(path.c_str());
  if (onCard && isReadable(path)) {
    activityManager.goToReader(path);
    return true;
  }
  LAMP_SHELF.didNotOpen(path, /*readerKnows=*/true);
  say(onCard ? tr(STR_LAMP_NOT_READABLE) : tr(STR_LAMP_NOT_ON_CARD));
  return false;
}

void LampScreen::closeBox() {
  RenderLock lock;
  menu.clear();
  sentence.clear();
}

// Any touch or key closes the box. True when it did.
bool LampScreen::boxInput() {
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    const LampRect box{BOX_X, menuTop, BOX_WIDTH, static_cast<int>(menu.size()) * ITEM_HEIGHT};
    const bool hit = !menu.empty() && box.contains(x, y);
    const StrId item = hit ? menu[static_cast<size_t>((y - menuTop) / ITEM_HEIGHT)] : StrId{};
    closeBox();
    if (hit) {
      haptic_feedback::touchAction();
      chosen(menuPlace, item);
    }
    return true;
  }
  const bool key = mappedInput.wasReleased(Button::Back) || mappedInput.wasReleased(Button::Confirm) ||
                   mappedInput.wasReleased(Button::NavNext) || mappedInput.wasReleased(Button::NavPrevious);
  if (!key && mappedInput.wasSwipe() == SwipeDir::None) return false;
  closeBox();
  return true;
}

void LampScreen::drawBox(LampPen& pen) {
  constexpr int LINE = 34;
  constexpr int PADDING = 24;
  if (!boxOpen()) return;
  std::vector<std::string> lines;
  LampRect box{BOX_X, menuTop, BOX_WIDTH, static_cast<int>(menu.size()) * ITEM_HEIGHT};
  if (menu.empty()) {
    lines = pen.lines(lamptype::BODY, sentence, BOX_WIDTH - 2 * PADDING, 6);
    box.h = static_cast<int>(lines.size()) * LINE + 2 * PADDING;
    box.y = (renderer.getScreenHeight() - box.h) / 2;
  }
  pen.fill({box.x - 4, box.y - 4, box.w + 8, box.h + 8}, false);
  pen.frame(box, 2);
  const int middle = box.x + box.w / 2;
  for (size_t i = 0; i < menu.size(); ++i) {
    const int top = box.y + static_cast<int>(i) * ITEM_HEIGHT;
    if (i > 0) pen.dotted(box.x + PADDING, box.right() - PADDING, top);
    pen.text(lamptype::BUTTON, middle, top + 43, I18N.get(menu[i]), LampPen::Align::Center, BOX_WIDTH - 2 * PADDING);
  }
  for (size_t i = 0; i < lines.size(); ++i) {
    pen.text(lamptype::BODY, middle, box.y + PADDING + 25 + static_cast<int>(i) * LINE, lines[i],
             LampPen::Align::Center);
  }
}

#endif
