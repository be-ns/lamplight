#pragma once

#if LAMPLIGHT

#include <memory>
#include <string>

#include "lamplight/LampScreen.h"

// A passage as a QR code, with one line that says where it is from. Any touch closes it.
class LampQrScreen final : public LampScreen {
 public:
  // The passage at `index` in the store of the open book. Nothing when memory is short.
  static std::unique_ptr<LampQrScreen> ofPassage(GfxRenderer& renderer, MappedInputManager& mappedInput, size_t index);
  // The most that a code holds while each of its squares is 4 px wide, which is 0.46 mm: a
  // phone reads that at arm's length. More text makes them too small.
  static constexpr size_t MOST_BYTES = 858;
  // Squares of 3 px: a phone reads them from nearby. Enough for a page of small type.
  static constexpr size_t PAGE_BYTES = 1732;
  LampQrScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string passage, std::string source,
               size_t most = MOST_BYTES)
      : LampScreen("LampQr", renderer, mappedInput),
        passage(std::move(passage)),
        source(std::move(source)),
        most(most) {}

 protected:
  void draw(LampPen& pen) override;
  int placeAt(int, int) const override { return 0; }
  void open(int) override { finish(); }
  void confirm() override { finish(); }

 private:
  const std::string passage;
  const std::string source;
  const size_t most;
};

#endif
