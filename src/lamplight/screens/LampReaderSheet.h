#pragma once

#if LAMPLIGHT

#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "lamplight/LampPen.h"
#include "lamplight/ReaderSheetLayout.h"

class MappedInputManager;

// What a tap on the middle of a page brings up: the time that is left and three words. Each
// word opens a list in the same sheet. The page stays in sight above it.
//
// EpubReaderActivity decides what the sheet says and what a touch does. The main loop changes
// the sheet while holding a RenderLock; drawing only reads it.
class LampReaderSheet {
 public:
  static constexpr int TRACK_LENGTH = 424;

  // Contents, Text and More are numbered like the tiles.
  static constexpr int TOOLBAR = -1;

  struct Row {
    std::string text;
    std::string value;
    int level = 0;
    bool here = false;  // where the reader is, or what is chosen
  };
  // What it says, asked for at each drawing.
  struct Content {
    std::string heading;
    std::string time;
    int position = 0;         // on the track
    std::vector<int> joints;  // in pixels along the track
    std::function<std::string(int)> trackText;
    std::function<Row(int)> row;
  };

  enum class Event : uint8_t { None, Close, Tile, Previous, Next, Track, Row, Redraw };
  struct Touch {
    Event event = Event::None;
    int value = 0;
  };

  // The three words and the time. `chapters` adds the way through a book.
  void showToolbar(int screenHeight, bool chapters);
  // A list, opened on the page that holds row `from`. `trackSteps` above it; 0 = no track.
  void showPanel(int screenHeight, int tile, int count, int from, int trackSteps);
  // True when there was another page of the list.
  bool turnList(int direction);
  int top() const { return at.top; }
  void draw(GfxRenderer& renderer, const Content& content) const;
  Touch touch(const MappedInputManager& input, int screenWidth);

 private:
  void drawTrack(LampPen& pen, const Content& content, int position) const;

  lamplight::ReaderSheetLayout at;
  int open = TOOLBAR;
  int count = 0;
  int page = 0;
  int steps = 0;  // places on the track, less one
  std::atomic<int> dragged{-1};
  bool moved = false;
  uint32_t movedAt = 0;
};

#endif
