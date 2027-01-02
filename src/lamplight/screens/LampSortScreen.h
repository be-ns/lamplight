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
  // Places: three in each row, then the tabs.
  enum Part : int { ON_HOME, TITLE, READ, PARTS };
  static constexpr int TABS = ROWS * PARTS;
  // `Chosen` is what stands on Home, from every source.
  enum class Tab : uint8_t { All, Unread, Chosen };

  using PieceState = lamplight::PieceState;
  struct Row {
    std::string path;
    std::string title;
    size_t next = 0;  // its place in Next, 0 = not chosen
    PieceState state = PieceState::Shelf;
  };

  size_t size() const { return tab == Tab::Chosen ? chosenPaths.size() : list.size(); }
  size_t pages() const { return (size() + ROWS - 1) / ROWS; }
  // Without a choice of order, "All" and "On Home" are left.
  std::vector<Tab> tabs() const;
  void loadTab(Tab wanted);
  void loadPage(size_t wanted);
  void add(const Row& row);
  void forgetHome(const std::string& path);
  void showHomeMenu(int place, const Row& row);
  void toggleRead(const Row& row);

  const PieceFilter filter;
  std::string label;
  PieceList list;
  Tab tab = Tab::All;
  std::vector<std::string> chosenPaths;  // as they were when the tab was opened
  size_t page = 0;
  std::vector<Row> rows;

  // What a piece was before it was touched here, so that a second touch makes it so again.
  std::vector<std::string> dropped;
  std::vector<std::pair<std::string, size_t>> wasOnHome;  // and its place there
  std::vector<std::string> wasResting;
};

#endif
