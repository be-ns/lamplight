#pragma once

#if LAMPLIGHT

#include <memory>
#include <string>
#include <vector>

#include "lamplight/LampScreen.h"
#include "lamplight/PieceList.h"

// Which issue do I want to open? A page of back issues: the numerals are the picture.
class LampIssuesScreen final : public LampScreen {
 public:
  LampIssuesScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, uint8_t source);
  void onEnter() override;

 protected:
  void draw(LampPen& pen) override;
  int placeAt(int x, int y) const override;
  void open(int place) override;
  void step(int direction) override;
  void swiped(MappedInputManager::SwipeDir direction) override;

 private:
  static constexpr int COLUMNS = 5;
  static constexpr int GRID = 25;
  // Places: the newest issue, a cell of the grid, and the cells at the foot.
  static constexpr int NEWEST = 0;
  static constexpr int CELL = 1;
  static constexpr int FOOT = CELL + GRID;

  struct Issue {
    std::string key;
    std::string numeral;
    std::string label;
    int year = 0;  // only on the newest issue of a year
    bool isOpen = false;
  };
  enum class Door : uint8_t { Special, Notes, Topics };

  void load();
  void markOpen();
  size_t pages() const { return issues.size() < 2 ? 1 : (issues.size() - 1 + GRID - 1) / GRID; }
  const Issue* cell(int index) const;
  static LampRect cellRect(int index);
  LampRect doorRect(size_t index) const;
  void push(std::unique_ptr<Activity> screen);
  void show(PieceFilter filter, std::string heading);
  void openDoor(Door door);

  const uint8_t source;
  std::string label;
  std::string lead;           // the first article of the newest issue
  std::vector<Issue> issues;  // numbered ones, newest first
  std::vector<Door> doors;
  std::string specialKey;  // when there is only one
  std::string specialLabel;
  size_t page = 0;
};

#endif
