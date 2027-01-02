#include "LampShelf.h"

#if LAMPLIGHT

#include <Epub.h>
#include <Fnv1a.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <ZipFile.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iterator>
#include <utility>

#include "FolderList.h"
#include "RecentBooksStore.h"
#include "sync/ReadingSessionLog.h"
#include "util/BookProgress.h"

using lamplight::Catalog;
using lamplight::Day;
using lamplight::FolderList;
using lamplight::IssueFile;
using lamplight::JsonRead;
using lamplight::NextList;
using lamplight::PieceState;
using lamplight::Source;
using lamplight::SourceKind;
using lamplight::TextRange;

namespace {

constexpr const char* NEXT_PATH = "/.crosspoint/lamplight/next.json";
constexpr const char* STATES_PATH = "/.crosspoint/lamplight/states.json";
constexpr const char* PACE_PATH = "/.crosspoint/lamplight/pace.json";
constexpr size_t MAX_STATES = 2000;
constexpr size_t MAX_STATES_BYTES = 1024 * 1024;
constexpr size_t MAX_SMALL_BYTES = 32768;
constexpr size_t FINISHED_BEFORE_TOPICS = 5;
constexpr size_t KNOWN_FILES = 24;
constexpr size_t HOME_SOURCES = 3;

uint64_t hashOf(const std::string& path) { return fnv1a::hash64(path.data(), path.size()); }

bool isText(const std::string_view name) {
  return name.ends_with(".xhtml") || name.ends_with(".html") || name.ends_with(".htm");
}

// Words in a book that was never opened, from the packed size of its chapters.
uint32_t wordsInFile(const std::string& path) {
  if (FsHelpers::hasXtcExtension(path)) return 0;
  if (!FsHelpers::hasEpubExtension(path)) {
    HalFile file = Storage.open(path.c_str());
    return file ? lamplight::wordsInBytes(static_cast<uint32_t>(file.fileSize64())) : 0;
  }
  uint32_t packed = 0;
  ZipFile(path).enumerateFileEntries([&packed](const std::string_view name, uint32_t, const uint32_t size) {
    if (isText(name)) packed += size;
  });
  return lamplight::wordsInPackedBytes(packed);
}

lamplight::PageRef pageOf(const BookPosition& position) {
  return {position.file, position.page, position.pages, position.before, position.through};
}

// File and page of a place, as one number.
uint32_t leftAt(const BookPosition& position) {
  return static_cast<uint32_t>(position.file) << 16 | static_cast<uint32_t>(position.page);
}

}  // namespace

LampShelf& LampShelf::getInstance() {
  static LampShelf shelf;
  return shelf;
}

Day LampShelf::today() {
  const auto now = static_cast<time_t>(readingSessionLog::clockNow());
  if (now <= 0) return 0;
  struct tm local;
  localtime_r(&now, &local);
  return lamplight::dayOf(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
}

// Loading and saving

void LampShelf::load() {
  if (!loaded) sourceList = lamplight::loadSources();
  loaded = true;
  if (!marksReadable) {
    JsonDocument doc(lamplight::psramJson());
    readMarks(doc);
  }
  if (!nextReadable) loadNext();
}

const std::vector<Source>& LampShelf::sources() {
  load();
  return sourceList;
}

void LampShelf::loadNext() {
  JsonDocument doc(lamplight::psramJson());
  const JsonRead result = lamplight::readJson(NEXT_PATH, doc, MAX_SMALL_BYTES);
  if (result == JsonRead::Failed) return;
  if (result == JsonRead::Damaged) lamplight::setAside(NEXT_PATH);
  nextReadable = true;
  for (const JsonVariantConst path : doc["chosen"].as<JsonArrayConst>()) {
    if (path.is<const char*>() && next.chosen.size() < NextList::HOLDS) next.add(path.as<const char*>());
  }
  for (const JsonVariantConst row : doc["snoozed"].as<JsonArrayConst>()) {
    if (row["path"].is<const char*>() && next.snoozed.size() < NextList::MAX_SNOOZED) {
      next.snoozed.push_back({row["path"].as<const char*>(), lamplight::dayFrom(row["until"] | "")});
    }
  }
  archivePick = doc["archive"]["path"] | "";
  archiveWeek = doc["archive"]["week"] | 0;
}

void LampShelf::saveNext() {
  nextChanged = false;
  if (!nextReadable) return;
  JsonDocument doc(lamplight::psramJson());
  doc["version"] = 1;
  const JsonArray chosen = doc["chosen"].to<JsonArray>();
  for (const std::string& path : next.chosen) chosen.add(path);
  const JsonArray snoozed = doc["snoozed"].to<JsonArray>();
  for (const NextList::Snoozed& item : next.snoozed) {
    const JsonObject row = snoozed.add<JsonObject>();
    row["path"] = item.path;
    row["until"] = lamplight::dateText(item.until);
  }
  doc["archive"]["path"] = archivePick;
  doc["archive"]["week"] = archiveWeek;
  lamplight::writeJson(NEXT_PATH, doc);
}

// Fills `doc` with states.json and what is not saved yet, and `marks` and `favoriteTopic` from it.
void LampShelf::readMarks(JsonDocument& doc) {
  const JsonRead result = lamplight::readJson(STATES_PATH, doc, MAX_STATES_BYTES);
  marksReadable = result != JsonRead::Failed;
  if (!marksReadable) return;
  if (result == JsonRead::Damaged) {
    lamplight::setAside(STATES_PATH);
    doc.clear();
  }
  doc["version"] = 1;
  if (!doc["items"].is<JsonArray>()) doc["items"].to<JsonArray>();
  const JsonArray items = doc["items"].as<JsonArray>();
  for (const Decision& decision : unsaved) {
    size_t at = 0;
    for (const JsonVariantConst item : items) {
      if (decision.path == (item["path"] | "")) {
        items.remove(at);
        break;
      }
      ++at;
    }
    if (decision.state.empty()) continue;
    while (items.size() >= MAX_STATES) items.remove(0);
    const JsonObject item = items.add<JsonObject>();
    item["path"] = decision.path;
    item["state"] = decision.state;
    item["changed"] = decision.changed;
    if (!decision.topic.empty()) item["topic"] = decision.topic;
    if (decision.left > 0) item["left"] = decision.left;
  }

  marks.clear();
  struct Count {
    std::string topic;
    size_t finished;
  };
  std::vector<Count> counts;
  size_t articles = 0;
  for (const JsonVariantConst item : items) {
    const std::string path = item["path"] | "";
    const bool dropped = strcmp(item["state"] | "", "dropped") == 0;
    marks.push_back((hashOf(path) & ~Mark{1}) | (dropped ? 1 : 0));
    const char* topic = item["topic"] | "";
    if (dropped || *topic == '\0') continue;
    ++articles;
    const auto count = std::find_if(counts.begin(), counts.end(), [&](const Count& c) { return c.topic == topic; });
    if (count == counts.end()) {
      counts.push_back({topic, 1});
    } else {
      ++count->finished;
    }
  }
  std::sort(marks.begin(), marks.end());
  favoriteTopic.clear();
  if (articles < FINISHED_BEFORE_TOPICS) return;
  favoriteTopic = std::max_element(counts.begin(), counts.end(), [](const Count& a, const Count& b) {
                    return a.finished < b.finished;
                  })->topic;
}

// Sets the stored state of a piece, or removes it when `state` is empty.
void LampShelf::mark(const std::string& path, const char* state, const std::string& topic, const uint32_t left) {
  std::erase_if(unsaved, [&](const Decision& decision) { return decision.path == path; });
  unsaved.push_back({path, state, topic, lamplight::dateText(today()), left});
  saveMarks();
}

void LampShelf::saveMarks() {
  JsonDocument doc(lamplight::psramJson());
  readMarks(doc);
  if (marksReadable && lamplight::writeJson(STATES_PATH, doc)) unsaved.clear();
}

const LampShelf::Mark* LampShelf::findMark(const std::string& path) const {
  const Mark wanted = hashOf(path) & ~Mark{1};
  const auto at = std::lower_bound(marks.begin(), marks.end(), wanted);
  return at != marks.end() && (*at & ~Mark{1}) == wanted ? &*at : nullptr;
}

// Plain CrossPoint and safe mode know no marks. When they opened a finished piece again, it stands
// on another page than the one it was left on here, and is being read again.
void LampShelf::checkReadElsewhere() {
  if (RECENT_BOOKS.getBooks().empty()) return;
  const std::string path = RECENT_BOOKS.getBooks().front().path;
  const Mark* found = findMark(path);
  BookPosition position;
  if (!found || (*found & 1) || !loadBookPosition(path, position) || position.pastEnd) return;
  if (lamplight::placeOf(pageOf(position), textOf(path, sourceOf(path), position)).lastPage) return;

  const uint32_t left = leftAt(position);
  JsonDocument doc(lamplight::psramJson());
  readMarks(doc);
  for (const JsonVariantConst item : doc["items"].as<JsonArrayConst>()) {
    if (path != (item["path"] | "") || (item["left"] | 0u) == left) continue;
    if (path != openedHere) {
      mark(path, "");
    } else {
      // The reader only looked something up in it.
      unsaved.push_back({path, "finished", item["topic"] | "", item["changed"] | "", left});
      saveMarks();
    }
    return;
  }
}

void LampShelf::loadPace() {
  if (paceLoaded) return;
  JsonDocument doc(lamplight::psramJson());
  const JsonRead result = lamplight::readJson(PACE_PATH, doc, MAX_SMALL_BYTES);
  if (result == JsonRead::Failed) return;
  if (result == JsonRead::Damaged) lamplight::setAside(PACE_PATH);
  paceLoaded = true;
  for (const JsonVariantConst sample : doc["words_per_minute"].as<JsonArrayConst>()) {
    if (pace.samples.size() < lamplight::Pace::KEPT) pace.samples.push_back(sample | uint16_t{0});
  }
}

// Pieces

uint8_t LampShelf::sourceOf(const std::string& path) {
  for (size_t i = 0; i < sourceList.size(); ++i) {
    if (sourceList[i].holds(path)) return static_cast<uint8_t>(i);
  }
  return LampPiece::NO_SOURCE;
}

// CrossPoint keeps a folder for each file it opened, named after the hash of the path.
// One look at their names saves a search on the card for every piece that was never opened.
bool LampShelf::wasOpened(const std::string& path) {
  if (!openedKnown) {
    openedPaths.clear();
    HalFile dir = Storage.open("/.crosspoint");
    while (dir) {
      HalFile file = dir.openNextFile();
      if (!file) break;
      char name[96];
      if (file.getName(name, sizeof(name)) == 0) continue;
      const char* number = strncmp(name, "epub_", 5) == 0 ? name + 5 : strncmp(name, "xtc_", 4) == 0 ? name + 4 : "";
      if (*number >= '0' && *number <= '9') openedPaths.push_back(strtoull(number, nullptr, 10));
    }
    std::sort(openedPaths.begin(), openedPaths.end());
    openedKnown = true;
  }
  return std::binary_search(openedPaths.begin(), openedPaths.end(), std::hash<std::string>{}(path));
}

PieceState LampShelf::stateOf(const std::string& path, const bool isNew, const Day added, BookPosition* position) {
  lamplight::PieceFacts facts;
  facts.isNew = isNew;
  facts.added = added;
  if (const Mark* mark = findMark(path)) {
    facts.dropped = (*mark & 1) != 0;
    facts.finished = !facts.dropped;
  } else {
    BookPosition found;
    if (wasOpened(path) && loadBookPosition(path, found)) {
      facts.finished = found.pastEnd;
      facts.started = !found.firstPage;
      if (position) *position = found;
    }
  }
  return lamplight::stateOf(facts, today());
}

// Title, author and length from the file itself.
const LampShelf::Known& LampShelf::readFile(const std::string& path) {
  const uint64_t hash = hashOf(path);
  const auto found = std::find_if(known.begin(), known.end(), [&](const Known& k) { return k.path == hash; });
  if (found != known.end()) return *found;
  Known file{hash, "", "", wordsInFile(path)};
  if (FsHelpers::hasEpubExtension(path)) {
    Epub(path, "/.crosspoint").loadMetadata(file.title, file.author);
  }
  if (file.title.empty()) file.title = FsHelpers::getFileNameWithoutExtension(path);
  if (known.size() == KNOWN_FILES) known.erase(known.begin());
  known.push_back(std::move(file));
  return known.back();
}

// Which part of the file is the text. Its reading position must be known.
TextRange LampShelf::textOf(const std::string& path, const uint8_t source, const BookPosition& position) {
  if (source != LampPiece::NO_SOURCE && sourceList[source].kind == SourceKind::Magazine) {
    Epub book(path, "/.crosspoint");
    if (book.load(false, true)) return lamplight::textOf(book, true);
  }
  return {0, position.files - 1, 0, std::max(position.textBytes, position.through)};
}

bool LampShelf::describe(const std::string& path, LampPiece& piece) {
  load();
  HalFile file = Storage.open(path.c_str());
  if (!file) return false;
  const Day added = lamplight::dayFromFat(file.modificationTime());
  file.close();

  const uint8_t source = sourceOf(path);
  if (source != LampPiece::NO_SOURCE) {
    IssueFile issue;
    if (issue.open(sourceList[source], lamplight::issueKeyOf(sourceList[source], path).c_str())) {
      const int index = issue.find(path);
      if (index >= 0) {
        describe(issue, static_cast<size_t>(index), source, piece);
        return true;
      }
    }
  }

  const Known& facts = readFile(path);
  BookPosition position;
  piece = {};
  piece.path = path;
  piece.title = facts.title;
  piece.author = facts.author;
  piece.source = source;
  const bool canBeNew = source == LampPiece::NO_SOURCE || sourceList[source].filesAreNew();
  piece.state = stateOf(path, canBeNew && added > 0, added, &position);
  piece.words = facts.words;
  if (position.textBytes > 0) {
    // The place and the pace count in the text only, so the words have to be those of the text.
    const TextRange text = textOf(path, source, position);
    piece.words = lamplight::wordsInBytes(text.end - text.start);
  }
  setPlace(piece, position);
  return true;
}

void LampShelf::describe(const IssueFile& issue, const size_t index, const uint8_t source, LampPiece& piece) {
  const lamplight::PieceRef ref = issue.at(index);
  BookPosition position;
  piece = {};
  piece.path = issue.pathOf(index);
  piece.title = ref.title;
  piece.standfirst = ref.standfirst;
  piece.author = ref.author;
  piece.topic = ref.topic;
  piece.source = source;
  piece.state = stateOf(piece.path, ref.isNew, ref.added, &position);
  piece.words = ref.words;
  setPlace(piece, position);
}

void LampShelf::setPlace(LampPiece& piece, const BookPosition& position) {
  if (piece.state != PieceState::Reading) return;
  piece.place = lamplight::placeOf(pageOf(position), textOf(piece.path, piece.source, position));
  piece.progress = piece.place.end;
}

lamplight::TimeLeft LampShelf::timeLeft(const LampPiece& piece) {
  return lamplight::timeLeft(piece.words, piece.place, wordsPerMinute());
}

uint16_t LampShelf::wordsPerMinute() {
  loadPace();
  return pace.wordsPerMinute();
}

std::vector<std::string> LampShelf::openIssues(const uint8_t source) {
  load();
  std::vector<std::string> keys;
  if (source >= sourceList.size()) return keys;
  for (const RecentBook& book : RECENT_BOOKS.getBooks()) {
    if (sourceOf(book.path) != source || stateOf(book.path, false, 0) != PieceState::Reading) continue;
    keys.push_back(lamplight::issueKeyOf(sourceList[source], book.path));
  }
  return keys;
}

// Home and Next

void LampShelf::loadHome(LampHome& home, const bool isHome) {
  home = {};
  load();
  homeShown |= isHome;
  if (isHome) home.unopened = std::exchange(unopened, {});
  const Day day = today();
  nextChanged |= next.wake(day);
  checkReadElsewhere();

  for (const RecentBook& book : RECENT_BOOKS.getBooks()) {
    if (findMark(book.path) || failedToOpen(book.path)) continue;
    auto piece = makeUniqueNoThrow<LampPiece>();
    if (!piece) {
      LOG_ERR("LAMP", "OOM: the open piece");
      break;
    }
    if (!describe(book.path, *piece) || piece->state != PieceState::Reading) continue;
    home.open = std::move(piece);
    break;
  }
  const std::string openPath = home.open ? home.open->path : "";

  // Without a card nothing exists. That is no reason to empty the list.
  if (Storage.exists("/.crosspoint")) {
    home.lostOne =
        std::erase_if(next.chosen, [](const std::string& path) { return !Storage.exists(path.c_str()); }) > 0;
    // Finished here, it has a mark and is gone already. This one was finished in plain CrossPoint.
    const auto readElsewhere = std::erase_if(next.chosen, [this](const std::string& path) {
      return !findMark(path) && stateOf(path, false, 0) == PieceState::Finished;
    });
    nextChanged |= home.lostOne || readElsewhere > 0;
  }

  std::vector<std::string> newest;                  // of the newest issues, in the order of their editors
  std::vector<std::pair<Day, std::string>> others;  // unread books and lessons
  for (size_t i = 0; i < sourceList.size(); ++i) {
    const Source& source = sourceList[i];
    LampSourceCell cell;
    cell.source = static_cast<uint8_t>(i);
    Catalog catalog;
    IssueFile issue;
    // Without its newest issue a magazine still has the others. A list of lessons has only the one file.
    if (catalog.open(source) && (issue.open(source, catalog.at(static_cast<size_t>(catalog.newest())).key) ||
                                 source.kind == SourceKind::Magazine)) {
      size_t pieces = 0;
      for (size_t k = 0; k < catalog.size(); ++k) {
        cell.total += strcmp(catalog.at(k).kind, "issue") == 0;
        pieces += static_cast<size_t>(std::max(0, catalog.at(k).pieces));
      }
      cell.issues = cell.total > 0;
      if (!cell.issues) cell.total = static_cast<uint16_t>(pieces);
      for (size_t k = 0; k < issue.size(); ++k) {
        const lamplight::PieceRef ref = issue.at(k);
        const std::string path = issue.pathOf(k);
        const PieceState state = stateOf(path, ref.isNew, ref.added);
        cell.fresh += state == PieceState::New && Storage.exists(path.c_str());
        if (!lamplight::isUnread(state)) continue;
        if (source.kind == SourceKind::Magazine) {
          newest.push_back(path);
        } else {
          others.emplace_back(ref.added, path);
        }
      }
    } else {
      const FolderList files(source);
      cell.total = static_cast<uint16_t>(files.size());
      size_t offered = 0;
      for (size_t k = 0; k < files.size(); ++k) {
        const Day added = files.added(k);
        const std::string path = files.pathOf(k);
        const PieceState state = stateOf(path, source.filesAreNew() && added > 0, added);
        cell.fresh += state == PieceState::New;
        // The list is newest first, so what follows the first few cannot come before them.
        if (offered > NextList::SHOWN || !lamplight::isUnread(state)) continue;
        offered += canOffer(path);
        others.emplace_back(added, path);
      }
    }
    if (home.cells.size() < HOME_SOURCES) home.cells.push_back(cell);
  }
  std::stable_sort(others.begin(), others.end(), [](const auto& a, const auto& b) { return a.first > b.first; });

  const size_t wanted = NextList::SHOWN + (home.open ? 0 : 1);
  std::vector<std::string> paths;
  for (const std::string& path : next.chosen) {
    if (path != openPath && !failedToOpen(path) && paths.size() < wanted) paths.push_back(path);
  }
  fill(paths, wanted, newest, others);
  if (paths.empty() && !next.snoozed.empty()) {
    ignoreSnoozes = true;
    fill(paths, wanted, newest, others);
    ignoreSnoozes = false;
  }
  for (const std::string& path : paths) {
    LampPiece piece;
    if (describe(path, piece)) home.next.push_back(std::move(piece));
  }
  if (nextChanged) saveNext();
}

// Whether Next may offer this piece by itself.
bool LampShelf::canOffer(const std::string& path) {
  return !path.empty() && !findMark(path) && !failedToOpen(path) && (ignoreSnoozes || !next.isSnoozed(path)) &&
         std::find(next.chosen.begin(), next.chosen.end(), path) == next.chosen.end() &&
         lamplight::isUnread(stateOf(path, false, 0)) && Storage.exists(path.c_str());
}

void LampShelf::fill(std::vector<std::string>& paths, const size_t count, const std::vector<std::string>& newest,
                     const std::vector<std::pair<Day, std::string>>& others) {
  if (paths.size() >= count) return;
  std::vector<std::vector<std::string>> lists(3);
  for (const std::string& path : newest) {
    if (lists[0].size() < count && canOffer(path)) lists[0].push_back(path);
  }
  if (std::string path = pickFromArchive(); !path.empty()) lists[1].push_back(std::move(path));
  for (const auto& [added, path] : others) {
    if (lists[2].size() >= count) break;
    if (canOffer(path)) lists[2].push_back(path);
  }
  lamplight::fillNext(paths, lists, count);
  if (paths.size() >= count) return;

  // Still room: one article from each issue after the one of the pick.
  lists.clear();
  const size_t missing = count - paths.size();
  eachBackIssue(archivePick, [&](const IssueFile& issue) {
    std::vector<std::string> articles;
    for (size_t i = 0; i < issue.size() && articles.size() < missing; ++i) {
      const std::string path = issue.pathOf(i);
      if (path != archivePick && canOffer(path)) articles.push_back(path);
    }
    if (!articles.empty()) lists.push_back(std::move(articles));
    return lists.size() < missing;
  });
  lamplight::fillNext(paths, lists, count);
}

// The back issues of all magazines, from the one after the issue of the piece `after`, and round
// to it. Until `visit` returns false.
template <class Visit>
void LampShelf::eachBackIssue(const std::string& after, const Visit& visit) {
  for (const Source& source : sourceList) {
    Catalog catalog;
    if (source.kind != SourceKind::Magazine || !catalog.open(source)) continue;
    const size_t count = catalog.size();
    const std::string key = lamplight::issueKeyOf(source, after);
    size_t first = 0;
    for (size_t k = 0; k < count; ++k) {
      if (key == catalog.at(k).key) first = k + 1;
    }
    for (size_t k = 0; k < count; ++k) {
      const size_t at = (first + k) % count;
      IssueFile issue;
      if (static_cast<int>(at) == catalog.newest() || !issue.open(source, catalog.at(at).key)) continue;
      if (!visit(issue)) return;
    }
  }
}

// One article from the back issues: of the topic that the reader finishes most, or, until
// there is one, the lead of an issue. The same one all week, then one from a following issue.
std::string LampShelf::pickFromArchive() {
  const int32_t week = lamplight::weekOf(today());
  if (archiveWeek == week && canOffer(archivePick)) return archivePick;

  std::string pick;
  std::string fallback;  // anything unread
  eachBackIssue(archivePick, [&](const IssueFile& issue) {
    for (size_t i = 0; i < issue.size() && pick.empty(); ++i) {
      const bool wanted = favoriteTopic.empty() ? i == 0 : favoriteTopic == issue.at(i).topic;
      if (!wanted && !fallback.empty()) continue;
      std::string path = issue.pathOf(i);
      if (path == archivePick || !canOffer(path)) continue;
      (wanted ? pick : fallback) = std::move(path);
    }
    return pick.empty();
  });
  if (pick.empty()) pick = std::move(fallback);
  if (pick.empty() && canOffer(archivePick)) pick = archivePick;
  if (pick != archivePick || week != archiveWeek) {
    archivePick = pick;
    archiveWeek = week;
    nextChanged = true;
  }
  return pick;
}

// Actions

std::string LampShelf::readNext(const std::string& path) {
  load();
  if (const Mark* found = findMark(path); found && (*found & 1)) mark(path, "");  // no longer dropped
  // Without a mark, Home would take a piece that was read before for one that was read since.
  if (!findMark(path) && stateOf(path, false, 0) == PieceState::Finished) mark(path, "finished");
  std::string movedOut = next.add(path);
  saveNext();
  return movedOut;
}

void LampShelf::moveTo(const std::string& path, const size_t place) {
  load();
  next.moveTo(path, place - 1);
  saveNext();
}

void LampShelf::notNow(const std::string& path) {
  load();
  next.notNow(path, today());
  saveNext();
}

void LampShelf::drop(const std::string& path) {
  load();
  mark(path, "dropped");
  if (next.remove(path)) saveNext();
  RECENT_BOOKS.removeByPath(path);
}

void LampShelf::finish(const std::string& path) {
  load();
  const Mark* before = findMark(path);
  if (!before || (*before & 1)) {
    LampPiece piece;
    describe(path, piece);
    // It can be marked as read on any page. Without that page it would look like read again elsewhere.
    BookPosition position;
    const bool inside = loadBookPosition(path, position) && !position.pastEnd;
    mark(path, "finished", piece.topic, inside ? leftAt(position) : 0);
  }
  if (next.remove(path)) saveNext();
}

void LampShelf::unread(const std::string& path) {
  load();
  if (findMark(path)) mark(path, "");
  // At its end or after it there is nothing left to go on with: it starts again at its first page.
  BookPosition position;
  if (!loadBookPosition(path, position)) return;
  const bool atEnd = lamplight::placeOf(pageOf(position), textOf(path, sourceOf(path), position)).lastPage;
  if (position.pastEnd || atEnd) forgetBookPosition(path);
}

const std::vector<std::string>& LampShelf::chosenNext() {
  load();
  return next.chosen;
}

bool LampShelf::nextIsFull() { return chosenNext().size() == NextList::HOLDS; }

bool LampShelf::isResting(const std::string& path) {
  load();
  return next.isSnoozed(path);
}

size_t LampShelf::placeInNext(const std::string& path) {
  load();
  const auto at = std::find(next.chosen.begin(), next.chosen.end(), path);
  return at == next.chosen.end() ? 0 : static_cast<size_t>(at - next.chosen.begin()) + 1;
}

void LampShelf::didNotOpen(const std::string& path, const bool readerKnows) {
  if (!failedToOpen(path)) failed.push_back(std::hash<std::string>{}(path));
  if (!readerKnows) unopened = path;
}

bool LampShelf::failedToOpen(const std::string& path) const {
  return std::find(failed.begin(), failed.end(), std::hash<std::string>{}(path)) != failed.end();
}

void LampShelf::opened(const std::string& path) {
  load();
  std::erase(failed, std::hash<std::string>{}(path));
  // After sleep, a restart or a sync the reader comes back by itself, without Home in between.
  const bool cameBack = !homeShown && (openedHere.empty() || openedHere == path);
  const Mark* found = findMark(path);
  if (found && (!cameBack || (*found & 1))) mark(path, "");
  homeShown = false;
  openedHere = path;
  if (!wasOpened(path)) {
    const size_t hash = std::hash<std::string>{}(path);
    openedPaths.insert(std::lower_bound(openedPaths.begin(), openedPaths.end(), hash), hash);
  }
}

void LampShelf::sitting(const std::string& path, const uint32_t seconds, const uint16_t fromBasisPoints,
                        const uint16_t toBasisPoints) {
  LampPiece piece;
  if (toBasisPoints <= fromBasisPoints || !describe(path, piece)) return;
  loadPace();
  // The basis points are of the whole file, and the words are those of its text.
  BookPosition position;
  TextRange text{0, 0, 0, 10000};
  float size = 10000;
  if (loadBookPosition(path, position) && position.textBytes > 0) {
    text = textOf(path, piece.source, position);
    size = static_cast<float>(position.textBytes);
  }
  const auto partBefore = [&](const uint16_t basisPoints) {
    const float at = size * static_cast<float>(basisPoints) / 10000 - static_cast<float>(text.start);
    return std::clamp(at / static_cast<float>(std::max<uint32_t>(text.end - text.start, 1)), 0.0f, 1.0f);
  };
  const float words = static_cast<float>(piece.words) * (partBefore(toBasisPoints) - partBefore(fromBasisPoints));
  if (!paceLoaded || !pace.add(static_cast<uint32_t>(words + 0.5f), seconds)) return;
  JsonDocument doc(lamplight::psramJson());
  doc["version"] = 1;
  const JsonArray samples = doc["words_per_minute"].to<JsonArray>();
  for (const uint16_t sample : pace.samples) samples.add(sample);
  lamplight::writeJson(PACE_PATH, doc);
}

void LampShelf::moved(const std::string& from, const std::string& to) {
  load();
  openedKnown = false;
  bool changed = lamplight::movePath(archivePick, from, to);
  for (std::string& path : next.chosen) changed |= lamplight::movePath(path, from, to);
  for (NextList::Snoozed& item : next.snoozed) changed |= lamplight::movePath(item.path, from, to);
  if (changed) saveNext();

  JsonDocument doc(lamplight::psramJson());
  readMarks(doc);
  std::vector<Decision> moves;
  for (const JsonVariantConst item : doc["items"].as<JsonArrayConst>()) {
    const std::string before = item["path"] | "";
    std::string path = before;
    if (!lamplight::movePath(path, from, to)) continue;
    moves.push_back({before});
    moves.push_back({path, item["state"] | "", item["topic"] | "", item["changed"] | "", item["left"] | 0u});
  }
  if (moves.empty()) return;
  unsaved.insert(unsaved.end(), std::make_move_iterator(moves.begin()), std::make_move_iterator(moves.end()));
  saveMarks();
}

#endif
