#pragma once

#if LAMPLIGHT

#include <string>
#include <vector>

#include "lamplight/LampScreen.h"

// The passages kept in the open book, in the order of its text. A tap goes to the page, a
// hold shows a passage as a QR code or removes it.
class LampPassagesScreen final : public LampScreen {
 public:
  // Finishes with a ProgressChangeResult, or with a MenuResult when the reader asks for the bookmarks.
  LampPassagesScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string bookTitle, bool hasBookmarks)
      : LampScreen("LampPassages", renderer, mappedInput),
        bookTitle(std::move(bookTitle)),
        hasBookmarks(hasBookmarks) {}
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
  static constexpr size_t ROWS = 4;
  static constexpr int BOOKMARKS = 100;  // a place below the rows

  struct Passage {
    size_t index;  // in the store
    std::vector<std::string> lines;
    std::string chapter;
  };

  size_t pages() const { return (order.size() + ROWS - 1) / ROWS; }
  void sort();
  void loadPage(size_t wanted);

  const std::string bookTitle;
  const bool hasBookmarks;
  std::vector<size_t> order;  // of the store's passages in the book
  size_t page = 0;
  std::vector<Passage> rows;
};

#endif
