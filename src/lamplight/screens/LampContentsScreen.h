#pragma once

#if LAMPLIGHT

#include <string>
#include <vector>

#include "lamplight/LampScreen.h"
#include "lamplight/PieceList.h"
#include "lamplight/PieceRow.h"

// What is in here, and how long does it take? An issue, a topic, the notes, or all books.
class LampContentsScreen final : public LampScreen {
 public:
  LampContentsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, PieceFilter filter, std::string heading);
  void onEnter() override;

 protected:
  void draw(LampPen& pen) override;
  int placeAt(int x, int y) const override;
  void open(int place) override;
  void hold(int place) override;
  void chosen(int place, StrId item) override;
  void step(int direction) override;
  void swiped(MappedInputManager::SwipeDir direction) override;

 private:
  static constexpr int ROWS = 5;
  static constexpr int SORT = ROWS;  // the place after the rows

  size_t pages() const { return (list.size() + ROWS - 1) / ROWS; }
  void loadList();
  void loadPage(size_t wanted);
  static LampRect rowRect(int row);

  const PieceFilter filter;
  std::string label;
  std::string heading;  // empty: how many there are
  PieceList list;
  size_t page = 0;
  std::vector<PieceRow> rows;
};

#endif
