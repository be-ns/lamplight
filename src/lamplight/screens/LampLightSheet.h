#pragma once

#if LAMPLIGHT

#include <atomic>

#include "activities/Activity.h"
#include "lamplight/LampPen.h"

// How do I make this comfortable? A sheet over the page: Night, the light, its warmth.
//
// The light follows the finger. The sheet itself is drawn again when the finger rests,
// because each redraw is a refresh of the panel.
class LampLightSheet final : public Activity {
 public:
  // CrossPoint knows its own panel by this name: the swipe that opens it does not open it twice.
  LampLightSheet(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("FrontlightPanel", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&& lock) override;
  void inkChanged() override { requestUpdate(); }

 private:
  enum class Track : uint8_t { None, Light, Warmth };

  int originX() const;
  bool followTouch();
  void moveTo(int x);
  void step(int direction);
  void tap(int x, int y);
  void drawTrack(LampPen& pen, int labelBaseline, int y, const char* name, const std::string& value, int position,
                 int positions) const;

  Track touched = Track::None;  // since the finger came down
  bool sliding = false;
  int startX = 0;
  int startY = 0;
  int lastX = 0;
  bool moved = false;  // the light is not as drawn
  bool everMoved = false;
  uint32_t movedAt = 0;
  bool clean = false;      // the next draw of the sheet clears the panel
  bool cleanPage = false;  // the page below does, when the sheet closes
  bool inkBelow = false;   // Night or day, as the page below is drawn
  std::atomic<bool> shown{false};
};

#endif
