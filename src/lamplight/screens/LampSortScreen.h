#pragma once

#if LAMPLIGHT

#include <string>
#include <vector>

#include "lamplight/LampScreen.h"
#include "lamplight/PieceList.h"

// Which of these do I want on Home, and which have I read? One touch for each answer.
class LampSortScreen final : public LampScreen {
 public:
  LampSortScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, PieceFilter filter);
  void onEnter() override;

 protected:
  void draw(LampPen& pen) override;
  int placeAt(int x, int y) const override;
  void open(int place) override;
  void chosen(int place, StrId item) override;
  void step(int direction) override;
  void swiped(MappedInputManager::SwipeDir direction) override;

 private:
  static constexpr int ROWS = 7;
  // Places: three in each row, then the two orders.
  enum Part : int { ON_HOME, TITLE, READ, PARTS };
  static constexpr int NEWEST = ROWS * PARTS;
  static constexpr int UNREAD = NEWEST + 1;

  using PieceState = lamplight::PieceState;
  struct Row {
    std::string path;
    std::string title;
    size_t next = 0;  // its place in Next, 0 = not chosen
    PieceState state = PieceState::Shelf;
  };

  size_t pages() const { return (list.size() + ROWS - 1) / ROWS; }
  void loadList(PieceList::Order wanted);
  void loadPage(size_t wanted);
  void add(const Row& row);
  void showHomeMenu(int place, const Row& row);
  void toggleRead(const Row& row);
  bool wasDropped(const std::string& path) const;

  const PieceFilter filter;
  std::string label;
  PieceList list;
  PieceList::Order order = PieceList::Order::Newest;
  size_t page = 0;
  std::vector<Row> rows;
  std::vector<std::string> dropped;  // touched here, and dropped before that: a second touch makes them so again
};

#endif
