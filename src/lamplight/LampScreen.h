#pragma once

#if LAMPLIGHT

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <LampSaves.h>

#include <atomic>
#include <initializer_list>
#include <string>
#include <vector>

#include "LampPen.h"
#include "activities/Activity.h"

// The base of Lamplight's own screens: places to touch at fixed positions, a small menu
// after a hold, and one line that says what happened. Nothing is drawn while a finger is
// down, because each redraw is a refresh of the panel. They stand upright, also over a page
// that lies on its side.
//
// `draw` runs on the render task, everything else on the main loop task. What `draw` reads
// is changed only while holding a RenderLock.
class LampScreen : public Activity {
 public:
  using Activity::Activity;
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&& lock) override;
  void inkChanged() override { requestUpdate(); }

 protected:
  static constexpr int NOWHERE = -1;
  static constexpr int LEFT = 28;
  static constexpr int RIGHT = 452;
  static constexpr int WIDTH = RIGHT - LEFT;

  virtual void draw(LampPen& pen) = 0;
  // The place at this point, or NOWHERE. Its number means whatever the screen says it does.
  virtual int placeAt(int x, int y) const = 0;
  virtual void open(int place) = 0;
  // Shows a menu for this place. Where it does not, a long press opens the place like a tap.
  virtual void hold(int) {}
  virtual void chosen(int, StrId) {}  // from the menu that `hold` showed
  virtual void step(int) {}           // side keys: 1 or -1
  virtual void swiped(MappedInputManager::SwipeDir) {}
  virtual void confirm() {}
  virtual void back() { finish(); }

  // A menu for the place at `rect`: below it, or above it when there is no room.
  void showMenu(int place, const LampRect& rect, std::initializer_list<StrId> items);
  void say(std::string sentence);
  // Goes to the reader. When the file is gone or can't be opened, says so here instead, and is false.
  bool openPiece(const std::string& path);
  bool boxOpen() const { return !menu.empty() || !sentence.empty(); }
  // The next draw clears the panel of old traces.
  void cleanNext() { refresh = HalDisplay::HALF_REFRESH; }

 private:
  static constexpr int BOX_X = 60;
  static constexpr int BOX_WIDTH = 360;
  static constexpr int ITEM_HEIGHT = 64;

  bool boxInput();
  void closeBox();
  void drawBox(LampPen& pen);

  std::vector<StrId> menu;
  int menuPlace = NOWHERE;
  int menuTop = 0;
  std::string sentence;
  HalDisplay::RefreshMode refresh = HalDisplay::FAST_REFRESH;
  GfxRenderer::Orientation orientationBelow = GfxRenderer::Orientation::Portrait;
  std::atomic<bool> shown{false};  // else a touch was meant for the screen before
  // The card did not take a save: said once over the foot of the screen, and no touch waits for it.
  lamplight::saves::Notice saveNotice;
};

#endif
