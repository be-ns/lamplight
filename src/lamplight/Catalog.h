#pragma once

#if LAMPLIGHT

#include <ArduinoJson.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "JsonFile.h"
#include "Shelf.h"

// The catalogs that tools/press writes into <source>/.catalog/. The reader only
// reads them. Everything they say is checked, because anyone can edit a card.
namespace lamplight {

enum class SourceKind : uint8_t { Magazine, Books, Lessons };

struct Source {
  std::string id;
  std::string title;
  std::string shortTitle;  // at most 9 characters, for its cell on Home
  SourceKind kind = SourceKind::Books;
  std::string folder;  // no trailing slash, and with the letters that the card has

  bool holds(std::string_view path) const {
    return path.size() > folder.size() + 1 && path.starts_with(folder) && path[folder.size()] == '/';
  }

  // Whether a young file is a new piece, where no catalog says it. Not in a magazine: its whole
  // archive comes to the card on one day.
  bool filesAreNew() const { return kind != SourceKind::Magazine; }
};

// An issue as index.json lists it. The strings live as long as the Catalog.
struct IssueRef {
  const char* key = "";
  const char* kind = "";  // issue, special, notes, lessons
  const char* label = "";
  const char* numeral = "";
  const char* lead = "";
  int year = 0;
  int pieces = 0;
};

// index.json, newest issue first.
class Catalog {
 public:
  Catalog() : doc(psramJson()) {}
  // False without a readable catalog: the source then shows the files in its folder.
  bool open(const Source& source);
  size_t size() const { return count; }
  IssueRef at(size_t index) const;
  // Position of the newest numbered issue, or of the first entry without one; -1 when empty.
  int newest() const;

 private:
  JsonDocument doc;
  size_t count = 0;
};

// A piece as its issue lists it. The strings live as long as the IssueFile.
struct PieceRef {
  const char* file = "";
  const char* title = "";
  const char* standfirst = "";
  const char* author = "";
  const char* topic = "";
  uint32_t words = 0;
  bool isNew = false;
  Day added = 0;
  Day published = 0;
};

// <key>.json: the pieces in the order they are shown.
class IssueFile {
 public:
  IssueFile() : doc(psramJson()) {}
  bool open(const Source& source, const char* key);
  size_t size() const { return count; }
  PieceRef at(size_t index) const;
  // The SD path of a piece, empty when the catalog names something outside the source.
  std::string pathOf(size_t index) const;
  // -1 when the issue does not list this path.
  int find(std::string_view path) const;
  const std::string& key() const { return issueKey; }

 private:
  JsonDocument doc;
  std::string base;  // folder of the files, with a trailing slash
  std::string issueKey;
  size_t count = 0;
};

// The key of the issue that a path in this source belongs to: its subfolder, or "all".
std::string issueKeyOf(const Source& source, std::string_view path);

// sources.json, or the three default sources.
std::vector<Source> loadSources();

}  // namespace lamplight

#endif
