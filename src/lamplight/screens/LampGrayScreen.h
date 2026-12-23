#pragma once

#if LAMPLIGHT

#include "lamplight/LampScreen.h"

// The first start: one line of letters with gray edges, and the question whether they are
// clean. Some panels show gray badly, and only the reader can see it.
class LampGrayScreen final : public LampScreen {
 public:
  // True once in the life of the device, when the question makes sense now. From then on
  // letters have the edges that are safe on this panel, until an answer comes: a restart in
  // the middle does not bring the question back.
  static bool takeQuestion();

  LampGrayScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : LampScreen("LampGray", renderer, mappedInput) {}
  void render(RenderLock&& lock) override;

 protected:
  void draw(LampPen& pen) override;
  int placeAt(int x, int y) const override;
  void open(int place) override;

 private:
  static constexpr int YES = 0;
  static constexpr int NO = 1;
};

#endif
