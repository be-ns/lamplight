#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace fake {
inline std::map<std::string, std::pair<std::string, std::string>> metadata;  // title, author
inline int metadataReads = 0;

struct SpineItem {
  std::string href;
  size_t until = 0;  // size of the book through this file
};
inline std::map<std::string, std::vector<SpineItem>> spines;
}  // namespace fake

class Epub {
 public:
  Epub(std::string path, const char*) : path(std::move(path)) {}
  bool loadMetadata(std::string& title, std::string& author) {
    ++fake::metadataReads;
    const auto found = fake::metadata.find(path);
    if (found == fake::metadata.end()) return false;
    title = found->second.first;
    author = found->second.second;
    return true;
  }
  bool load(bool, bool) const { return fake::spines.count(path) != 0; }
  int getSpineItemsCount() const { return static_cast<int>(fake::spines.at(path).size()); }
  fake::SpineItem getSpineItem(const int i) const { return fake::spines.at(path).at(static_cast<size_t>(i)); }
  size_t getCumulativeSpineItemSize(const int i) const { return getSpineItem(i).until; }

 private:
  std::string path;
};
