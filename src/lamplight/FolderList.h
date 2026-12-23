#pragma once

#if LAMPLIGHT

#include <cstdint>
#include <string>
#include <vector>

#include "Catalog.h"

namespace lamplight {

// The books in a source that has no catalog, newest file first. Read from the folder
// itself and not from the library index: books that a computer put on the card do not
// mark that index as old.
class FolderList {
 public:
  explicit FolderList(const Source& source);
  size_t size() const { return entries.size(); }
  std::string pathOf(size_t index) const;
  Day added(size_t index) const { return dayFromFat(entries[index].stamp); }

 private:
  struct Entry {
    uint32_t name;   // offset in names
    uint32_t stamp;  // date and time of the file
  };

  std::string folder;
  std::string names;  // paths below the folder, each ended by a NUL
  std::vector<Entry> entries;
};

}  // namespace lamplight

#endif
