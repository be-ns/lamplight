#pragma once

#if LAMPLIGHT

#include <string>
#include <vector>

#include "lamplight/LampScreen.h"

// The topics of a source, each a way into its archive.
class LampTopicsScreen final : public LampScreen {
 public:
  LampTopicsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, uint8_t source);
  void onEnter() override;

 protected:
  void draw(LampPen& pen) override;
  int placeAt(int x, int y) const override;
  void open(int place) override;
  void step(int direction) override;
  void swiped(MappedInputManager::SwipeDir direction) override;

 private:
  static constexpr size_t ROWS = 9;
  size_t pages() const { return (topics.size() + ROWS - 1) / ROWS; }

  const uint8_t source;
  std::string label;
  std::vector<std::string> topics;
  size_t page = 0;
};

#endif
