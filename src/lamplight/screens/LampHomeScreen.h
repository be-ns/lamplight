#pragma once

#if LAMPLIGHT

#include <string>
#include <vector>

#include "lamplight/HomeCover.h"
#include "lamplight/LampScreen.h"
#include "lamplight/LampShelf.h"
#include "lamplight/PieceRow.h"

// What do I read now? The open piece, three to read next, and a door to each source.
class LampHomeScreen final : public LampScreen {
 public:
  LampHomeScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, bool clean);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  bool preventAutoSleep() override { return cover.making(); }
  bool isHomeActivity() const override { return true; }

 protected:
  void draw(LampPen& pen) override;
  int placeAt(int x, int y) const override;
  void open(int place) override;
  void hold(int place) override;
  void chosen(int place, StrId item) override;
  void step(int direction) override;
  void confirm() override;
  void back() override {}

 private:
  // Places: the Continue cell, the rows of Next, the source cells, and Settings.
  static constexpr int CONTINUE = 0;
  static constexpr int NEXT = 1;
  static constexpr int SOURCES = 4;
  static constexpr int SETTINGS_WORD = 7;

  struct Cell {
    LampSourceCell source;
    std::string name;
    std::string count;
  };

  void load(bool readerKnows = false);  // `readerKnows` that a file is gone
  bool exists(int place) const;
  static LampRect rectOf(int place, size_t cells);
  void drawHeader(LampPen& pen) const;
  void drawContinue(LampPen& pen) const;
  bool drawCover(LampPen& pen) const;
  void drawLeadFoot(LampPen& pen) const;
  void drawNext(LampPen& pen) const;
  void drawSources(LampPen& pen) const;

  bool hasLead = false;
  bool isOpen = false;  // the lead is being read; else it is offered
  LampPiece lead;
  HomeCover cover;  // of the lead
  std::string leadFrom;
  std::string leadTime;
  std::vector<PieceRow> next;
  std::vector<Cell> cells;
  std::string date;
  bool batteryLow = false;
  bool stale = false;      // it still shows a piece that did not open, below the sentence that says so
  int selected = NOWHERE;  // with the side keys
};

#endif
