#pragma once

#if LAMPLIGHT

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Catalog.h"
#include "FolderList.h"
#include "LampShelf.h"

// Which pieces of a source a contents screen shows. One of the three, or all of them.
struct PieceFilter {
  uint8_t source = 0;
  std::string issue;  // its key: the order of the editors
  std::string kind;   // every issue of this kind as one list, newest piece first
  std::string topic;  // newest piece first
};

// The pieces of one contents screen, read a page at a time. What was dropped stays, at the
// end: that is where it can be opened again.
class PieceList {
 public:
  // ByState: what is being read, then what is new, and last what was finished or dropped.
  enum class Order : uint8_t { ByState, Newest };
  void load(LampShelf& shelf, const PieceFilter& filter, Order order = Order::ByState);
  bool isFolder() const { return files != nullptr; }  // only then there is a choice of order
  size_t size() const { return entries.size(); }
  std::vector<LampPiece> page(LampShelf& shelf, size_t first, size_t count) const;

  // The topics of a source, in alphabetical order.
  static std::vector<std::string> topics(const lamplight::Source& source);

 private:
  struct Entry {
    uint16_t issue;  // in `keys`; not used for the files of a folder
    uint16_t piece;
  };

  void loadCatalog(LampShelf& shelf, const lamplight::Catalog& catalog, const PieceFilter& filter);
  void loadFolder(LampShelf& shelf, Order order);

  uint8_t source = 0;
  std::vector<std::string> keys;
  std::unique_ptr<lamplight::FolderList> files;  // for a source without a catalog
  std::vector<Entry> entries;
};

#endif
