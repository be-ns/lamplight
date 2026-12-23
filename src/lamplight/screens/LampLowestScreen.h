#pragma once

#if LAMPLIGHT

#include "lamplight/LampScreen.h"

// How dark can it be, so that I can still read with ease? The dimmest light waits while the
// eyes adjust. From "Start" on it goes up one step every two seconds, over text of the size
// that is read, until the page is tapped.
class LampLowestScreen final : public LampScreen {
 public:
  // `asked`: it came by itself on the first evening, over a page or Home, and the Home key goes back there.
  LampLowestScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const bool asked = false)
      : LampScreen("LampLowest", renderer, mappedInput), asked(asked) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  bool handleHomeGesture() override;

 protected:
  void draw(LampPen& pen) override;
  int placeAt(int x, int y) const override;
  void open(int place) override;
  void step(int direction) override;
  void confirm() override { open(phase == Phase::Waiting ? START : KEEP); }

 private:
  enum class Phase : uint8_t { Waiting, Rising, Stopped };

  static constexpr int PAGE = 0;
  static constexpr int START = 1;
  static constexpr int KEEP = 2;
  static constexpr uint32_t STEP_MS = 2000;

  void show(int wanted, Phase next);

  const bool asked;
  int light = 1;
  Phase phase = Phase::Waiting;
  uint32_t risenAt = 0;
};

#endif
