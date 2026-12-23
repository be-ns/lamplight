#pragma once

#if LAMPLIGHT

#include <memory>
#include <string>
#include <vector>

#include "lamplight/LampScreen.h"
#include "lamplight/PieceRow.h"

// The end of a piece: what was kept from it, and what comes next. It lies over the reader,
// so that the last page and the page of a passage are one touch away. The result is that
// page, or cancelled for the last one.
class LampFinishScreen final : public LampScreen {
 public:
  LampFinishScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string path)
      : LampScreen("LampFinish", renderer, mappedInput), path(std::move(path)) {}
  void onEnter() override;

 protected:
  void draw(LampPen& pen) override;
  int placeAt(int x, int y) const override;
  void open(int place) override;
  void hold(int place) override;
  void chosen(int place, StrId item) override;
  void step(int direction) override;
  void confirm() override;

 private:
  // Places: the passages, the next piece, and Close.
  static constexpr int KEPT = 0;
  static constexpr int KEPT_MAX = 2;
  static constexpr int NEXT = KEPT_MAX;
  static constexpr int CLOSE = NEXT + 1;

  struct Passage {
    size_t index;  // in the store
    std::vector<std::string> lines;
    int top;  // of the first line, before `shift`
  };

  void loadPassages();
  bool exists(int place) const;
  LampRect rectOf(int place) const;
  void showQr(size_t index);

  const std::string path;
  std::string title;
  std::vector<Passage> passages;
  std::string more;
  std::unique_ptr<PieceRow> next;
  int shift = 0;
  int selected = NOWHERE;  // with the side keys
};

#endif
