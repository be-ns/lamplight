#include "Catalog.h"

#if LAMPLIGHT

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstring>

namespace lamplight {
namespace {

constexpr size_t MAX_CATALOG_BYTES = 65536;
constexpr size_t MAX_ISSUES = 200;
constexpr size_t MAX_PIECES = 60;
constexpr size_t MAX_SOURCES = 8;
constexpr int CATALOG_VERSION = 2;
constexpr const char* SOURCES_PATH = "/.crosspoint/lamplight/sources.json";

// Keys become file names.
bool isKey(const std::string_view key) {
  return !key.empty() && key.size() <= 40 && std::all_of(key.begin(), key.end(), [](const char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
  });
}

bool staysInside(const std::string_view file) {
  if (file.empty() || file.front() == '/' || file.size() > 240) return false;
  size_t start = 0;
  while (start <= file.size()) {
    const size_t slash = std::min(file.find('/', start), file.size());
    const std::string_view part = file.substr(start, slash - start);
    if (part.empty() || part == "." || part == "..") return false;
    start = slash + 1;
  }
  return true;
}

const char* text(const JsonVariantConst value) { return value | ""; }

bool readCatalog(const std::string& path, JsonDocument& doc) {
  doc.clear();
  if (readJson(path.c_str(), doc, MAX_CATALOG_BYTES) != JsonRead::Ok) return false;
  if ((doc["version"] | 0) == CATALOG_VERSION) return true;
  LOG_ERR("LAMP", "%s is not version %d", path.c_str(), CATALOG_VERSION);
  return false;
}

std::string catalogPath(const Source& source, const char* name) {
  return source.folder + "/.catalog/" + name + ".json";
}

SourceKind kindFrom(const std::string_view kind) {
  if (kind == "article") return SourceKind::Magazine;
  return kind == "lesson" ? SourceKind::Lessons : SourceKind::Books;
}

const char* nameOf(const SourceKind kind) {
  switch (kind) {
    case SourceKind::Magazine:
      return "article";
    case SourceKind::Lessons:
      return "lesson";
    default:
      return "book";
  }
}

std::vector<Source> defaultSources() {
  return {{"wip", "Works in Progress", "Magazine", SourceKind::Magazine, "/Works in Progress"},
          {"books", "Books", "Books", SourceKind::Books, "/Books"},
          {"lessons", "Lessons", "Lessons", SourceKind::Lessons, "/Lessons"}};
}

// The card finds /Books also when the folder is called books. CrossPoint files a book's place
// under the real name, so that is the one to use.
std::string nameOnCard(const std::string& folder) {
  std::string real;
  size_t at = 0;
  while (at < folder.size()) {
    const size_t end = std::min(folder.find('/', at + 1), folder.size());
    char name[256];
    HalFile dir = Storage.open(folder.substr(0, end).c_str());
    if (!dir || dir.getName(name, sizeof(name)) == 0) return folder;
    real += std::string("/") + name;
    at = end;
  }
  return real;
}

void writeSources(const std::vector<Source>& sources) {
  JsonDocument doc(psramJson());
  doc["version"] = 1;
  const JsonArray list = doc["sources"].to<JsonArray>();
  for (const Source& source : sources) {
    const JsonObject row = list.add<JsonObject>();
    row["id"] = source.id;
    row["title"] = source.title;
    row["short_title"] = source.shortTitle;
    row["kind"] = nameOf(source.kind);
    row["folder"] = source.folder;
  }
  writeJson(SOURCES_PATH, doc);
}

}  // namespace

bool Catalog::open(const Source& source) {
  count = 0;
  if (!readCatalog(catalogPath(source, "index"), doc)) return false;
  // Drop what cannot be opened once, here, so that positions stay simple.
  const JsonArray issues = doc["issues"].as<JsonArray>();
  for (size_t i = 0; i < issues.size();) {
    if (isKey(text(issues[i]["key"])) && i < MAX_ISSUES) {
      ++i;
    } else {
      issues.remove(i);
    }
  }
  count = issues.size();
  return count > 0;
}

IssueRef Catalog::at(const size_t index) const {
  const JsonVariantConst issue = doc["issues"][index];
  return {text(issue["key"]),  text(issue["kind"]), text(issue["label"]), text(issue["numeral"]),
          text(issue["lead"]), issue["year"] | 0,   issue["pieces"] | 0};
}

int Catalog::newest() const {
  for (size_t i = 0; i < count; ++i) {
    if (strcmp(at(i).kind, "issue") == 0) return static_cast<int>(i);
  }
  return count > 0 ? 0 : -1;
}

bool IssueFile::open(const Source& source, const char* key) {
  count = 0;
  issueKey.clear();
  if (!isKey(key) || !readCatalog(catalogPath(source, key), doc)) return false;
  issueKey = key;
  base = source.folder + "/";
  if (issueKey != "all") base += issueKey + "/";
  count = std::min(doc["pieces"].size(), MAX_PIECES);
  return count > 0;
}

PieceRef IssueFile::at(const size_t index) const {
  const JsonVariantConst piece = doc["pieces"][index];
  PieceRef ref;
  ref.file = text(piece["file"]);
  ref.title = text(piece["title"]);
  ref.standfirst = text(piece["standfirst"]);
  ref.author = text(piece["author"]);
  ref.topic = text(piece["topic"]);
  ref.words = piece["words"] | 0u;
  ref.isNew = strcmp(text(piece["shelf"]), "new") == 0;
  ref.added = dayFrom(text(piece["added"]));
  ref.published = dayFrom(text(piece["published"]));
  return ref;
}

std::string IssueFile::pathOf(const size_t index) const {
  const char* file = text(doc["pieces"][index]["file"]);
  return staysInside(file) ? base + file : std::string();
}

int IssueFile::find(const std::string_view path) const {
  if (!path.starts_with(base)) return -1;
  const std::string_view file = path.substr(base.size());
  for (size_t i = 0; i < count; ++i) {
    if (file == text(doc["pieces"][i]["file"])) return static_cast<int>(i);
  }
  return -1;
}

std::string issueKeyOf(const Source& source, const std::string_view path) {
  if (!source.holds(path)) return "";
  const std::string_view rest = path.substr(source.folder.size() + 1);
  const size_t slash = rest.find('/');
  return slash == std::string_view::npos ? "all" : std::string(rest.substr(0, slash));
}

static std::vector<Source> readSources() {
  JsonDocument doc(psramJson());
  const JsonRead result = readJson(SOURCES_PATH, doc, 8192);
  if (result == JsonRead::Failed) return defaultSources();
  std::vector<Source> sources;
  if (result == JsonRead::Ok) {
    for (const JsonVariantConst row : doc["sources"].as<JsonArrayConst>()) {
      Source source{text(row["id"]), text(row["title"]), text(row["short_title"]), kindFrom(text(row["kind"])),
                    text(row["folder"])};
      while (source.folder.size() > 1 && source.folder.back() == '/') source.folder.pop_back();
      if (source.folder.size() < 2 || source.folder.front() != '/' || !staysInside(source.folder.substr(1))) continue;
      if (source.title.empty()) source.title = source.folder.substr(source.folder.rfind('/') + 1);
      if (source.shortTitle.empty()) source.shortTitle = source.title;
      if (source.id.empty()) source.id = source.shortTitle;
      sources.push_back(std::move(source));
      if (sources.size() == MAX_SOURCES) break;
    }
    if (!sources.empty()) return sources;
  }
  if (result != JsonRead::Missing) setAside(SOURCES_PATH);
  sources = defaultSources();
  writeSources(sources);
  return sources;
}

std::vector<Source> loadSources() {
  std::vector<Source> sources = readSources();
  for (Source& source : sources) source.folder = nameOnCard(source.folder);
  return sources;
}

}  // namespace lamplight

#endif
