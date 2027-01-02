#pragma once

#if LAMPLIGHT

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Catalog.h"
#include "Shelf.h"
#include "TextPlace.h"

struct BookPosition;

// Something to read, with all that a screen shows of it.
struct LampPiece {
  static constexpr uint8_t NO_SOURCE = 255;

  std::string path;  // its identity
  std::string title;
  std::string standfirst;
  std::string author;
  std::string topic;
  uint8_t source = NO_SOURCE;  // position in LampShelf::sources()
  lamplight::PieceState state = lamplight::PieceState::Shelf;
  uint32_t words = 0;  // 0 = not known
  // Both only while it is being read.
  lamplight::TextPlace place;
  float progress = 0;  // place.end
};

// One cell for each source at the foot of Home.
struct LampSourceCell {
  uint8_t source = 0;
  uint16_t fresh = 0;   // pieces that are new
  uint16_t total = 0;   // issues, or pieces in a source without issues
  bool issues = false;  // which of the two `total` counts
};

struct LampHome {
  std::unique_ptr<LampPiece> open;  // being read; nothing on a fresh card
  std::vector<LampPiece> next;      // one more than Home shows when `open` is empty, to fill its place
  std::vector<LampSourceCell> cells;
  bool lostOne = false;  // a chosen piece is no longer on the card, and left Next
  std::string unopened;  // the piece that sent the reader back here, when nobody said why. Only once
};

// Pieces, Sources and Next: the one place that knows them. It reads the catalogs on the
// card, CrossPoint's reading positions and its recent books, and keeps what the reader
// decided in /.crosspoint/lamplight/. Call it from the main loop task only.
class LampShelf {
 public:
  static LampShelf& getInstance();
  LampShelf() = default;
  LampShelf(const LampShelf&) = delete;
  LampShelf& operator=(const LampShelf&) = delete;

  const std::vector<lamplight::Source>& sources();
  void loadHome(LampHome& home, bool isHome = true);  // false for a list over the reader, which stays open

  // Everything known about the piece at this path. False when it is not on the card.
  bool describe(const std::string& path, LampPiece& piece);
  void describe(const lamplight::IssueFile& issue, size_t index, uint8_t source, LampPiece& piece);
  lamplight::PieceState stateOf(const std::string& path, bool isNew, lamplight::Day added,
                                BookPosition* position = nullptr);
  lamplight::TimeLeft timeLeft(const LampPiece& piece);
  uint16_t wordsPerMinute();
  // Keys of the issues in which something is being read.
  std::vector<std::string> openIssues(uint8_t source);

  // What the reader does with a piece.
  std::string readNext(const std::string& path);  // the path that a full Next let go, or nothing
  void moveToTop(const std::string& path) { moveTo(path, 1); }
  void moveTo(const std::string& path, size_t place);  // as `placeInNext` counts: from 1
  void notNow(const std::string& path);
  void drop(const std::string& path);
  void finish(const std::string& path);
  void unread(const std::string& path);          // not finished after all
  const std::vector<std::string>& chosenNext();  // what the reader chose for Home, in its order
  bool nextIsFull();
  bool isResting(const std::string& path);      // after "Not now"
  size_t placeInNext(const std::string& path);  // 1 is next, 0 = the reader did not choose it
  void opened(const std::string& path);         // brings back a dropped piece, and a finished one that was picked
  // The file is gone or damaged. Until it opens after all, or the reader restarts, Home does not show it.
  void didNotOpen(const std::string& path, bool readerKnows);
  void sitting(const std::string& path, uint32_t seconds, uint16_t fromBasisPoints, uint16_t toBasisPoints);
  void moved(const std::string& from, const std::string& to);

  static lamplight::Day today();

 private:
  // Hash of a path. The lowest bit says dropped, else finished.
  using Mark = uint64_t;
  struct Decision {
    std::string path;
    std::string state;  // empty = neither finished nor dropped
    std::string topic;
    std::string changed;
    uint32_t left = 0;  // file and page at which a finished piece was closed, when not at its end
  };
  struct Known {
    uint64_t path;
    std::string title;
    std::string author;
    uint32_t words;
  };

  void load();
  void loadNext();
  void saveNext();
  void mark(const std::string& path, const char* state, const std::string& topic = "", uint32_t left = 0);
  void saveMarks();
  void readMarks(JsonDocument& doc);
  const Mark* findMark(const std::string& path) const;
  void checkReadElsewhere();
  uint8_t sourceOf(const std::string& path);
  bool wasOpened(const std::string& path);
  const Known& readFile(const std::string& path);
  lamplight::TextRange textOf(const std::string& path, uint8_t source, const BookPosition& position);
  void setPlace(LampPiece& piece, const BookPosition& position);
  bool canOffer(const std::string& path);
  bool failedToOpen(const std::string& path) const;
  void fill(std::vector<std::string>& paths, size_t count, const std::vector<std::string>& newest,
            const std::vector<std::pair<lamplight::Day, std::string>>& others);
  template <class Visit>
  void eachBackIssue(const std::string& after, const Visit& visit);
  std::string pickFromArchive();
  void loadPace();

  bool loaded = false;
  std::vector<lamplight::Source> sourceList;

  bool nextReadable = false;  // else next.json could not be read, and must not be replaced
  bool nextChanged = false;
  bool ignoreSnoozes = false;
  lamplight::NextList next;
  std::string archivePick;
  int32_t archiveWeek = 0;

  bool marksReadable = false;
  std::vector<Mark> marks;        // sorted
  std::vector<Decision> unsaved;  // could not be written, on a full card. The next write takes them along
  bool homeShown = false;         // since the reader last started
  std::string openedHere;         // the last piece that this build opened
  std::vector<size_t> failed;     // hashes of what did not open since the start
  std::string unopened;           // see LampHome
  std::string favoriteTopic;

  bool paceLoaded = false;
  lamplight::Pace pace;

  bool openedKnown = false;
  std::vector<size_t> openedPaths;  // hashes, sorted: only these can have a reading position
  std::vector<Known> known;         // the last files read, so that paging back is quick
};

#define LAMP_SHELF LampShelf::getInstance()

#endif
