#include <HalMemory.h>
#include <HalStorage.h>
#include <LibraryBuilder.h>
#include <RecentBooksStore.h>
#include <gtest/gtest.h>

#include <functional>

#include "Epub.h"
#include "lamplight/LampShelf.h"
#include "lamplight/PieceList.h"
#include "sync/ReadingSessionLog.h"
#include "util/BookProgress.h"

using namespace lamplight;

// The real filter lives beside the library builder, which this test does not need.
bool library::isLibraryBookFile(const std::string_view path) {
  return path.ends_with(".epub") || path.ends_with(".txt");
}

namespace fake {
std::map<std::string, BookPosition> positions;
int positionReads = 0;
}  // namespace fake

bool loadBookPosition(const std::string& path, BookPosition& position) {
  ++fake::positionReads;
  const auto found = fake::positions.find(path);
  if (found == fake::positions.end()) return false;
  position = found->second;
  return true;
}

void forgetBookPosition(const std::string& path) { fake::positions.erase(path); }

namespace {

constexpr const char* WIP = "/Works in Progress";
constexpr int64_t DECEMBER_23 = 1798027200;  // 2026-12-23 12:00 UTC, a Wednesday
constexpr int64_t A_DAY = 86400;
constexpr const char* NEXT = "/.crosspoint/lamplight/next.json";
constexpr const char* STATES = "/.crosspoint/lamplight/states.json";

uint32_t stamp(const int year, const int month, const int day) {
  return static_cast<uint32_t>((year - 1980) << 9 | month << 5 | day) << 16;
}

class Shelf : public testing::Test {
 protected:
  void SetUp() override {
    setenv("TZ", "UTC0", 1);
    fake::reset();
    fake::noMemory = false;
    fake::powerCut = false;
    fake::metadata.clear();
    fake::spines.clear();
    fake::positions.clear();
    fake::positionReads = 0;
    fake::clock = DECEMBER_23;
    RECENT_BOOKS.books.clear();
    Storage.mkdir("/.crosspoint");
    restart();
  }

  void restart() { shelf = std::make_unique<LampShelf>(); }

  struct Article {
    std::string name;
    std::string topic;
  };

  static void write(const std::string& path, const std::string& bytes) { fake::add(path, bytes); }
  static std::string read(const std::string& path) {
    const auto& bytes = fake::files.at(path)->bytes;
    return {bytes.begin(), bytes.end()};
  }

  // Issues newest first, as tools/press writes them.
  static void addMagazine(const std::vector<std::pair<std::string, std::vector<Article>>>& issues) {
    std::string index;
    for (size_t i = 0; i < issues.size(); ++i) {
      const auto& [key, articles] = issues[i];
      std::string pieces;
      for (const Article& article : articles) {
        write(std::string(WIP) + "/" + key + "/" + article.name + ".epub", "book");
        pieces += (pieces.empty() ? "" : ",") + std::string(R"({"file":")") + article.name + R"(.epub","title":")" +
                  article.name + R"(","standfirst":"S","author":"A","topic":")" + article.topic +
                  R"(","words":2300,"added":"2026-12-20","shelf":")" + (i == 0 ? "new" : "back") + R"("})";
      }
      write(std::string(WIP) + "/.catalog/" + key + ".json",
            R"({"version":2,"key":")" + key + R"(","pieces":[)" + pieces + "]}");
      const char* kind = key == "special" || key == "notes" ? key.c_str() : "issue";
      index += (index.empty() ? "" : ",") + std::string(R"({"key":")") + key + R"(","kind":")" + kind +
               R"(","label":"Issue )" + key + R"(","year":2026,"pieces":)" + std::to_string(articles.size()) + "}";
    }
    write(std::string(WIP) + "/.catalog/index.json", R"({"version":2,"issues":[)" + index + "]}");
  }

  static std::string article(const std::string& key, const std::string& name) {
    return std::string(WIP) + "/" + key + "/" + name + ".epub";
  }

  // As if the reader had this piece open, and left it at this place.
  void leaveAt(const std::string& path, const BookPosition& position) {
    fake::positions[path] = position;
    Storage.mkdir(("/.crosspoint/epub_" + std::to_string(std::hash<std::string>{}(path)) + "_4_1").c_str());
    std::erase_if(RECENT_BOOKS.books, [&](const RecentBook& book) { return book.path == path; });
    RECENT_BOOKS.books.insert(RECENT_BOOKS.books.begin(), {path});
    shelf->opened(path);
  }

  // On this page of a book that is one file of 16500 bytes, counted from 0.
  void leaveOn(const std::string& path, const int page, const int pages) {
    leaveAt(path,
            {.textBytes = 16500, .firstPage = page == 0, .files = 1, .page = page, .pages = pages, .through = 16500});
  }
  void leaveInside(const std::string& path) { leaveOn(path, 5, 10); }
  void leaveAtTheEnd(const std::string& path) {
    leaveAt(path, {.progress = 1, .textBytes = 16500, .pastEnd = true, .files = 1, .file = 1});
  }

  PieceState stateOf(const std::string& path) {
    LampPiece piece;
    EXPECT_TRUE(shelf->describe(path, piece));
    return piece.state;
  }

  LampHome home() {
    LampHome loaded;
    shelf->loadHome(loaded);
    return loaded;
  }

  std::vector<std::string> nextTitles() {
    std::vector<std::string> titles;
    for (const LampPiece& piece : home().next) titles.push_back(piece.title);
    return titles;
  }

  std::unique_ptr<LampShelf> shelf;
};

using Titles = std::vector<std::string>;

TEST_F(Shelf, EmptyCardHasNothingAndWritesTheSources) {
  const LampHome loaded = home();
  EXPECT_FALSE(loaded.open);
  EXPECT_TRUE(loaded.next.empty());
  ASSERT_EQ(loaded.cells.size(), 3u);
  EXPECT_EQ(shelf->sources()[loaded.cells[0].source].shortTitle, "Magazine");
  EXPECT_NE(read("/.crosspoint/lamplight/sources.json").find("/Works in Progress"), std::string::npos);
}

TEST_F(Shelf, OwnSourcesReplaceTheDefaults) {
  write("/.crosspoint/lamplight/sources.json",
        R"({"version":1,"sources":[{"title":"Essays","kind":"article","folder":"/Essays/"},)"
        R"({"title":"Bad","folder":"../x"},{"title":"Root","folder":"/"}]})");
  ASSERT_EQ(shelf->sources().size(), 1u);
  EXPECT_EQ(shelf->sources()[0].folder, "/Essays");
  EXPECT_EQ(shelf->sources()[0].shortTitle, "Essays");
}

TEST_F(Shelf, HomeShowsWhatIsReadAndCountsIssues) {
  addMagazine({{"26", {{"one", "Cities"}, {"two", "Energy"}, {"three", ""}}}, {"25", {{"old", ""}}}});
  write("/Books/Ship.epub", "book");
  leaveInside(article("26", "one"));
  const LampHome loaded = home();
  ASSERT_TRUE(loaded.open);
  EXPECT_EQ(loaded.open->title, "one");
  EXPECT_EQ(loaded.open->state, PieceState::Reading);
  EXPECT_EQ(shelf->timeLeft(*loaded.open), (TimeLeft{TimeLeft::Unit::Minutes, 5}));
  ASSERT_EQ(loaded.cells.size(), 3u);
  EXPECT_TRUE(loaded.cells[0].issues);
  EXPECT_EQ(loaded.cells[0].total, 2);
  EXPECT_EQ(loaded.cells[0].fresh, 2);
  EXPECT_FALSE(loaded.cells[1].issues);
  EXPECT_EQ(loaded.cells[1].total, 1);
}

TEST_F(Shelf, AnOpenerAloneIsNotReading) {
  addMagazine({{"26", {{"one", ""}}}});
  leaveAt(article("26", "one"), {.progress = 0.01f, .firstPage = true});
  const LampHome loaded = home();
  EXPECT_FALSE(loaded.open);
  ASSERT_EQ(loaded.next.size(), 1u);
  EXPECT_EQ(loaded.next[0].state, PieceState::New);
}

TEST_F(Shelf, FillsNextFromIssueArchiveAndBooks) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}, {"three", ""}}}, {"25", {{"lead25", ""}, {"other", ""}}}});
  fake::add("/Books/Older.epub", "book", stamp(2026, 1, 1));
  fake::add("/Books/Newer.epub", "book", stamp(2026, 12, 1));
  leaveInside(article("26", "one"));
  EXPECT_EQ(nextTitles(), (Titles{"two", "lead25", "Newer"}));
}

TEST_F(Shelf, WithNothingOpenOneMoreFillsItsPlace) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}, {"three", ""}, {"four", ""}, {"five", ""}}}});
  EXPECT_EQ(nextTitles(), (Titles{"one", "two", "three", "four"}));
}

TEST_F(Shelf, ChosenPiecesComeFirstAndSurviveARestart) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}}}, {"25", {{"a", ""}, {"b", ""}, {"c", ""}, {"d", ""}, {"e", ""}}}});
  EXPECT_EQ(shelf->readNext(article("25", "b")), "");
  EXPECT_EQ(shelf->readNext(article("25", "c")), "");
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"b", "c", "one", "a"}));
  shelf->moveToTop(article("25", "c"));
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"c", "b", "one", "a"}));
  shelf->readNext(article("25", "d"));
  shelf->readNext(article("25", "e"));
  shelf->readNext(article("26", "one"));
  EXPECT_EQ(shelf->readNext(article("26", "two")), article("26", "one"));
}

TEST_F(Shelf, NotNowHidesForSevenDays) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}}}});
  shelf->notNow(article("26", "one"));
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"two"}));
  fake::clock += 6 * A_DAY;
  EXPECT_EQ(nextTitles(), (Titles{"two"}));
  fake::clock += A_DAY;
  EXPECT_EQ(nextTitles(), (Titles{"one", "two"}));
}

TEST_F(Shelf, NextIsNeverEmptyWhileSomethingIsUnread) {
  addMagazine({{"26", {{"one", ""}}}});
  shelf->notNow(article("26", "one"));
  EXPECT_EQ(nextTitles(), (Titles{"one"}));
  shelf->drop(article("26", "one"));
  EXPECT_TRUE(nextTitles().empty());
}

TEST_F(Shelf, NextFindsTheLastUnreadPieceOfTheArchive) {
  addMagazine({{"26", {{"one", ""}}}, {"25", {{"a", ""}, {"b", ""}}}, {"24", {{"c", ""}, {"d", ""}}}});
  for (const auto& path : {article("26", "one"), article("25", "a"), article("25", "b"), article("24", "c")}) {
    shelf->finish(path);
  }
  EXPECT_EQ(nextTitles(), (Titles{"d"}));
}

TEST_F(Shelf, ArchivePickStaysAWeekAndChangesOnMonday) {
  addMagazine({{"26", {{"one", ""}}}, {"25", {{"lead25", ""}}}, {"24", {{"lead24", ""}}}});
  EXPECT_EQ(nextTitles(), (Titles{"one", "lead25", "lead24"}));
  fake::clock += 4 * A_DAY;  // Sunday
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"one", "lead25", "lead24"}));
  fake::clock += A_DAY;
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"one", "lead24", "lead25"}));
  shelf->notNow(article("24", "lead24"));
  EXPECT_EQ(nextTitles(), (Titles{"one", "lead25"}));
}

TEST_F(Shelf, ArchiveFollowsTheTopicAfterFiveArticles) {
  addMagazine(
      {{"26", {{"one", "Cities"}, {"two", "Cities"}, {"three", "Energy"}, {"four", "Cities"}, {"five", "Food"}}},
       {"25", {{"lead25", "Energy"}, {"town", "Cities"}}}});
  for (const char* name : {"one", "two", "three", "four"}) shelf->finish(article("26", name));
  EXPECT_EQ(nextTitles(), (Titles{"five", "lead25", "town"}));
  shelf->finish(article("26", "five"));
  fake::clock += 7 * A_DAY;
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"town", "lead25"}));
}

TEST_F(Shelf, DropLeavesContinueAndNextUntilOpenedAgain) {
  addMagazine({{"26", {{"one", ""}}}});
  const std::string path = article("26", "one");
  shelf->readNext(path);
  leaveInside(path);
  ASSERT_TRUE(home().open);
  shelf->drop(path);
  EXPECT_FALSE(home().open);
  EXPECT_TRUE(home().next.empty());
  restart();
  LampPiece piece;
  ASSERT_TRUE(shelf->describe(path, piece));
  EXPECT_EQ(piece.state, PieceState::Dropped);
  leaveInside(path);
  restart();
  ASSERT_TRUE(home().open);
  EXPECT_EQ(home().open->path, path);
}

TEST_F(Shelf, ReadNextBringsADroppedPieceBack) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}}}});
  const std::string path = article("26", "one");
  shelf->drop(path);
  EXPECT_EQ(nextTitles(), (Titles{"two"}));
  shelf->readNext(path);
  EXPECT_NE(stateOf(path), PieceState::Dropped);
  EXPECT_EQ(nextTitles(), (Titles{"one", "two"}));
  restart();
  EXPECT_NE(stateOf(path), PieceState::Dropped);
}

TEST_F(Shelf, ReadNextOnADroppedPieceThatWasReadToTheEndKeepsIt) {
  addMagazine({{"26", {{"one", ""}}}});
  const std::string path = article("26", "one");
  leaveAtTheEnd(path);
  shelf->drop(path);
  shelf->readNext(path);
  EXPECT_EQ(stateOf(path), PieceState::Finished);
  EXPECT_EQ(nextTitles(), (Titles{"one"}));
}

TEST_F(Shelf, WhatDoesNotOpenIsNotOfferedUntilItDoes) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}, {"three", ""}}}});
  const std::string open = article("26", "one");
  const std::string chosen = article("26", "two");
  const std::string offered = article("26", "three");
  leaveInside(open);
  shelf->readNext(chosen);
  for (const auto& path : {open, chosen, offered}) shelf->didNotOpen(path, /*readerKnows=*/true);
  EXPECT_FALSE(home().open);
  EXPECT_TRUE(home().next.empty());

  leaveInside(open);
  ASSERT_TRUE(home().open);
  EXPECT_EQ(home().open->path, open);
  EXPECT_TRUE(home().next.empty());

  // The next start tries them again, and the choice was kept.
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"two", "three"}));
}

TEST_F(Shelf, HomeHearsOnceWhatSentTheReaderBack) {
  addMagazine({{"26", {{"one", ""}}}});
  const std::string path = article("26", "one");
  shelf->didNotOpen(path, /*readerKnows=*/false);
  LampHome aside;
  shelf->loadHome(aside, false);  // a list over the reader says nothing
  EXPECT_TRUE(aside.unopened.empty());
  EXPECT_EQ(home().unopened, path);
  EXPECT_TRUE(home().unopened.empty());
  shelf->didNotOpen(path, /*readerKnows=*/true);
  EXPECT_TRUE(home().unopened.empty());
}

TEST_F(Shelf, BooksFinishedBeforeLamplightAreFinished) {
  write("/Books/Done.epub", "book");
  leaveAt("/Books/Done.epub", {.progress = 1, .textBytes = 1000, .pastEnd = true});
  LampPiece piece;
  ASSERT_TRUE(shelf->describe("/Books/Done.epub", piece));
  EXPECT_EQ(piece.state, PieceState::Finished);
  EXPECT_TRUE(home().next.empty());
}

TEST_F(Shelf, BooksGetTitleAndLengthFromTheirFile) {
  write("/Books/Sea/ship.epub", "book");
  write("/Books/plain.txt", std::string(16500, 'x'));
  write("/Books/.hidden.epub", "book");
  fake::metadata["/Books/Sea/ship.epub"] = {"The Ship", "Ada Quill"};
  EXPECT_EQ(home().cells[1].total, 2);
  LampPiece piece;
  ASSERT_TRUE(shelf->describe("/Books/Sea/ship.epub", piece));
  EXPECT_EQ(piece.title, "The Ship");
  EXPECT_EQ(piece.author, "Ada Quill");
  EXPECT_EQ(piece.words, wordsInPackedBytes(6000));
  ASSERT_TRUE(shelf->describe("/Books/plain.txt", piece));
  EXPECT_EQ(piece.title, "plain");
  EXPECT_EQ(shelf->timeLeft(piece), (TimeLeft{TimeLeft::Unit::Minutes, 10}));
}

TEST_F(Shelf, OnlyOpenedPiecesCostASearchForTheirPlace) {
  std::vector<Article> articles;
  for (int i = 0; i < 40; ++i) articles.push_back({"piece" + std::to_string(i), ""});
  addMagazine({{"26", articles}});
  home();
  EXPECT_EQ(fake::positionReads, 0);
}

TEST_F(Shelf, ALostFileLeavesNextButALostCardDoesNot) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}}}});
  shelf->readNext(article("26", "one"));
  shelf->readNext(article("26", "two"));
  Storage.remove(article("26", "one").c_str());
  LampHome loaded = home();
  EXPECT_TRUE(loaded.lostOne);
  ASSERT_EQ(loaded.next.size(), 1u);
  EXPECT_FALSE(home().lostOne);

  const auto card = fake::files;
  fake::files.clear();
  loaded = home();
  EXPECT_FALSE(loaded.lostOne);
  EXPECT_TRUE(loaded.next.empty());
  fake::files = card;
  EXPECT_EQ(nextTitles(), (Titles{"two"}));
}

TEST_F(Shelf, DamagedFilesAreSetAsideAndReplaced) {
  addMagazine({{"26", {{"one", ""}}}});
  write(NEXT, R"({"version":1,"chosen":["/Bo)");
  write(STATES, "");
  write("/.crosspoint/lamplight/sources.json", "[]");
  write("/.crosspoint/lamplight/pace.json", "?");
  EXPECT_EQ(nextTitles(), (Titles{"one"}));
  EXPECT_TRUE(Storage.exists((std::string(NEXT) + ".bad").c_str()));
  EXPECT_TRUE(Storage.exists((std::string(STATES) + ".bad").c_str()));
  EXPECT_TRUE(Storage.exists("/.crosspoint/lamplight/sources.json.bad"));
  shelf->finish(article("26", "one"));
  restart();
  EXPECT_TRUE(nextTitles().empty());
}

TEST_F(Shelf, WrongTypesInValidJsonDoNoHarm) {
  addMagazine({{"26", {{"one", ""}}}});
  write(NEXT, R"({"chosen":[1,null,{"a":2}],"snoozed":"x","archive":7})");
  write(STATES, R"({"items":{"path":3}})");
  EXPECT_EQ(nextTitles(), (Titles{"one"}));
  shelf->drop(article("26", "one"));
  restart();
  EXPECT_TRUE(nextTitles().empty());
}

TEST_F(Shelf, NoMemoryNeverReplacesTheFiles) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}}}});
  shelf->readNext(article("26", "two"));
  shelf->drop(article("26", "one"));
  const std::string next = read(NEXT);
  const std::string states = read(STATES);
  restart();
  fake::noMemory = true;
  home();
  shelf->drop(article("26", "two"));
  shelf->notNow(article("26", "two"));
  fake::noMemory = false;
  EXPECT_EQ(read(NEXT), next);
  EXPECT_EQ(read(STATES), states);
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"two"}));
}

TEST_F(Shelf, AFullCardKeepsTheOldFileAndTheDecision) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}}}});
  shelf->drop(article("26", "one"));
  const std::string states = read(STATES);
  fake::failWritePath = std::string(STATES) + ".tmp";
  shelf->drop(article("26", "two"));
  EXPECT_EQ(read(STATES), states);
  EXPECT_TRUE(nextTitles().empty());
}

TEST_F(Shelf, CatalogCannotLeadOutOfItsFolder) {
  addMagazine({{"26", {{"one", ""}}}});
  write("/secret.epub", "book");
  write(
      std::string(WIP) + "/.catalog/26.json",
      R"({"version":2,"key":"26","pieces":[{"file":"../../secret.epub","title":"x"},{"file":"/secret.epub"},{"file":""},)"
      R"({"title":"none"},{"file":"one.epub","title":"one"}]})");
  EXPECT_EQ(nextTitles(), (Titles{"one"}));
  write(std::string(WIP) + "/.catalog/index.json",
        R"({"version":2,"issues":[{"key":"../26","kind":"issue"},{"key":7},{"key":"26","kind":"issue"}]})");
  EXPECT_EQ(home().cells[0].total, 1);
}

TEST_F(Shelf, WithoutACatalogTheFolderIsEnough) {
  write(article("26", "loose"), "book");
  write(std::string(WIP) + "/.catalog/index.json", R"({"version":1,"issues":[{"key":"26"}]})");
  const LampHome loaded = home();
  EXPECT_FALSE(loaded.cells[0].issues);
  EXPECT_EQ(loaded.cells[0].total, 1);
  ASSERT_EQ(loaded.next.size(), 1u);
  EXPECT_EQ(loaded.next[0].title, "loose");
}

TEST_F(Shelf, DecisionsFollowAMovedFolder) {
  write("/Books/A/one.epub", "book");
  write("/Books/A/two.epub", "book");
  shelf->readNext("/Books/A/one.epub");
  shelf->drop("/Books/A/two.epub");
  Storage.rename("/Books/A", "/Books/B");
  shelf->moved("/Books/A", "/Books/B");
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"one"}));
  LampPiece piece;
  ASSERT_TRUE(shelf->describe("/Books/B/two.epub", piece));
  EXPECT_EQ(piece.state, PieceState::Dropped);
}

TEST_F(Shelf, LearnsThePaceOfTheReader) {
  addMagazine({{"26", {{"one", ""}}}});
  const std::string path = article("26", "one");
  for (int i = 0; i < 5; ++i) shelf->sitting(path, 230, 0, 5000);  // 1150 words in 230 s: 300 a minute
  shelf->sitting(path, 600, 5000, 5000);                           // nothing read
  restart();
  LampPiece piece;
  ASSERT_TRUE(shelf->describe(path, piece));
  EXPECT_EQ(shelf->timeLeft(piece), (TimeLeft{TimeLeft::Unit::Minutes, 8}));
}

TEST_F(Shelf, WorksWithoutAClock) {
  fake::clock = 0;
  addMagazine({{"26", {{"one", ""}, {"two", ""}}}, {"25", {{"lead25", ""}}}});
  shelf->notNow(article("26", "one"));
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"two", "lead25"}));
  fake::clock = DECEMBER_23;
  EXPECT_EQ(nextTitles(), (Titles{"two", "lead25"}));
  fake::clock += 7 * A_DAY;
  EXPECT_EQ(nextTitles()[0], "one");
}

TEST_F(Shelf, KeepsTwoThousandDecisions) {
  std::string items;
  for (int i = 0; i < 2000; ++i) {
    items += (i ? "," : "") + std::string(R"({"path":"/Books/)") + std::to_string(i) + R"(.epub","state":"dropped"})";
  }
  write(STATES, R"({"version":1,"items":[)" + items + "]}");
  write("/Books/0.epub", "book");
  write("/Books/1.epub", "book");
  write("/Books/last.epub", "book");
  shelf->finish("/Books/last.epub");
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"0"}));  // the oldest one made room
}

// Findings of the review

TEST_F(Shelf, ThePageThatWasLeftGivesTheTimeAndTheRule) {
  addMagazine({{"26", {{"one", ""}}}});
  const std::string path = article("26", "one");
  fake::spines[path] = {{"opener.xhtml", 1000}, {"text.xhtml", 11000}, {"sources.xhtml", 14000}, {"end.xhtml", 15000}};
  BookPosition position{
      .textBytes = 15000, .files = 4, .file = 1, .page = 4, .pages = 10, .before = 1000, .through = 11000};
  const auto left = [&] {
    leaveAt(path, position);
    const LampHome loaded = home();
    EXPECT_TRUE(loaded.open);
    return std::pair(loaded.open->progress, shelf->timeLeft(*loaded.open));
  };
  // 2300 words. The page itself is read by the rule, and still to be read by the time.
  EXPECT_EQ(left(), std::pair(0.5f, TimeLeft{TimeLeft::Unit::Minutes, 6}));
  position.page = 8;
  EXPECT_EQ(left(), std::pair(0.9f, TimeLeft{TimeLeft::Unit::LastPage, 0}));
  // In the sources the text is over.
  position = {.textBytes = 15000, .files = 4, .file = 2, .page = 0, .pages = 3, .before = 11000, .through = 14000};
  EXPECT_EQ(left(), std::pair(1.0f, TimeLeft{TimeLeft::Unit::LastPage, 0}));
}

TEST_F(Shelf, ThePaceCountsOnlyTheText) {
  addMagazine({{"26", {{"one", ""}}}});
  const std::string path = article("26", "one");
  fake::spines[path] = {{"text.xhtml", 10000}, {"sources.xhtml", 20000}};
  leaveAt(path, {.textBytes = 20000, .files = 2, .file = 0, .page = 5, .pages = 10, .through = 10000});
  // The whole text in the first half of the file: 2300 words in 460 s are 300 a minute.
  for (int i = 0; i < 5; ++i) shelf->sitting(path, 460, 0, 5000);
  for (int i = 0; i < 5; ++i) shelf->sitting(path, 460, 5000, 10000);  // no text
  LampPiece piece;
  ASSERT_TRUE(shelf->describe(path, piece));
  piece.place = {};
  EXPECT_EQ(shelf->timeLeft(piece), (TimeLeft{TimeLeft::Unit::Minutes, 8}));
}

TEST_F(Shelf, AnArticleOutsideTheCatalogCountsItsTextToo) {
  addMagazine({{"26", {{"one", ""}}}});
  const std::string path = article("26", "loose");
  write(path, "book");
  fake::spines[path] = {{"text.xhtml", 11000}, {"sources.xhtml", 22000}};
  leaveAt(path, {.textBytes = 22000, .files = 2, .file = 0, .page = 0, .pages = 10, .through = 11000});
  LampPiece piece;
  ASSERT_TRUE(shelf->describe(path, piece));
  EXPECT_EQ(piece.words, lamplight::wordsInBytes(11000));
}

TEST_F(Shelf, WakingUpAfterTheEndKeepsItFinished) {
  addMagazine({{"26", {{"one", "Cities"}}}});
  const std::string path = article("26", "one");
  leaveInside(path);
  home();
  shelf->opened(path);
  leaveAtTheEnd(path);
  shelf->finish(path);
  // Asleep on the end screen. Awake, the reader opens the last page by itself.
  restart();
  leaveOn(path, 9, 10);
  EXPECT_NE(read(STATES).find("Cities"), std::string::npos);
  EXPECT_EQ(stateOf(path), PieceState::Finished);
  EXPECT_FALSE(home().open);
  // Picked from a list, it is open again.
  shelf->opened(path);
  EXPECT_EQ(stateOf(path), PieceState::Reading);
}

// The Finish screen lies over the reader and shows what is next. A sync from the last page then
// starts the reader again, without Home in between.
TEST_F(Shelf, TheListOverTheReaderIsNotHome) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}}}});
  const std::string path = article("26", "one");
  const std::string again = article("26", "two");
  leaveInside(again);
  shelf->finish(again);
  shelf->readNext(again);  // once more, on purpose
  home();
  shelf->opened(path);
  leaveAtTheEnd(path);
  shelf->finish(path);
  LampHome next;
  shelf->loadHome(next, false);
  ASSERT_FALSE(next.next.empty());
  EXPECT_EQ(next.next[0].path, again);
  shelf->opened(path);
  leaveOn(path, 9, 10);
  EXPECT_EQ(stateOf(path), PieceState::Finished);
  // Another piece does not come back by itself. It was picked.
  shelf->opened(again);
  EXPECT_EQ(stateOf(again), PieceState::Reading);
}

TEST_F(Shelf, AMagazineWithoutItsCatalogHasNothingNew) {
  for (int i = 0; i < 30; ++i) {
    fake::add(article("2" + std::to_string(i % 7), "a" + std::to_string(i)), "book", stamp(2026, 12, 20));
  }
  fake::add("/Books/Ship.epub", "book", stamp(2026, 12, 20));
  const LampHome loaded = home();
  EXPECT_EQ(loaded.cells[0].fresh, 0);
  EXPECT_EQ(loaded.cells[0].total, 30);
  EXPECT_EQ(loaded.cells[1].fresh, 1);
  EXPECT_EQ(stateOf(article("20", "a0")), PieceState::Shelf);
}

TEST_F(Shelf, ADamagedNewestIssueLeavesTheOthers) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}}}, {"25", {{"lead25", ""}}}, {"24", {{"lead24", ""}}}});
  write(std::string(WIP) + "/.catalog/26.json", R"({"version":2,"key":"26","pie)");
  const LampHome loaded = home();
  EXPECT_TRUE(loaded.cells[0].issues);
  EXPECT_EQ(loaded.cells[0].total, 3);
  EXPECT_EQ(loaded.cells[0].fresh, 0);
  EXPECT_EQ(nextTitles(), (Titles{"lead25", "lead24"}));
}

TEST_F(Shelf, APowerCutWhileSavingKeepsTheDecisionsBefore) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}, {"three", ""}}}});
  shelf->readNext(article("26", "three"));
  shelf->drop(article("26", "one"));
  fake::powerCut = true;
  shelf->readNext(article("26", "two"));
  shelf->drop(article("26", "two"));
  fake::powerCut = false;
  ASSERT_FALSE(Storage.exists(NEXT));
  ASSERT_FALSE(Storage.exists(STATES));
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"three", "two"}));
  shelf->notNow(article("26", "two"));
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"three"}));
}

TEST_F(Shelf, TakesTheNameOfTheFolderFromTheCard) {
  fake::add("/books/Ship.epub", "book", stamp(2026, 12, 20));
  fake::openPathAliases["/Books"] = "/books";
  leaveInside("/books/Ship.epub");
  EXPECT_EQ(shelf->sources()[1].folder, "/books");
  const LampHome loaded = home();
  ASSERT_TRUE(loaded.open);
  EXPECT_EQ(loaded.open->source, 1);
  EXPECT_EQ(loaded.cells[1].total, 1);
  EXPECT_EQ(loaded.cells[1].fresh, 0);
  EXPECT_NE(read("/.crosspoint/lamplight/sources.json").find("/Books"), std::string::npos);
}

TEST_F(Shelf, TheArchiveGoesThroughAllIssues) {
  std::vector<std::pair<std::string, std::vector<Article>>> issues = {{"26", {{"one", ""}}}};
  for (int i = 25; i > 20; --i) issues.push_back({std::to_string(i), {{"lead" + std::to_string(i), ""}, {"b", ""}}});
  addMagazine(issues);
  // The row after the one of the newest issue.
  Titles picks;
  for (int week = 0; week < 7; ++week) {
    restart();
    picks.push_back(nextTitles()[1]);
    fake::clock += 7 * A_DAY;
  }
  EXPECT_EQ(picks, (Titles{"lead25", "lead24", "lead23", "lead22", "lead21", "lead25", "lead24"}));
}

TEST_F(Shelf, CountsOnlyWhatIsOnTheCard) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}, {"three", ""}}}});
  Storage.remove(article("26", "three").c_str());
  EXPECT_EQ(home().cells[0].fresh, 2);
  // CrossPoint can move a finished book away, and its mark goes along.
  shelf->finish(article("26", "one"));
  Storage.mkdir("/read");
  Storage.rename(article("26", "one").c_str(), "/read/one.epub");
  shelf->moved(article("26", "one"), "/read/one.epub");
  EXPECT_EQ(home().cells[0].fresh, 1);
}

TEST_F(Shelf, AFullCardLosesNoneOfTheDecisions) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}, {"three", ""}, {"four", ""}, {"five", ""}}}});
  const auto fullCard = [] { fake::failWritePath = std::string(STATES) + ".tmp"; };
  fullCard();
  shelf->drop(article("26", "one"));
  fullCard();
  shelf->drop(article("26", "two"));
  EXPECT_EQ(nextTitles(), (Titles{"three", "four", "five"}));
  Storage.mkdir("/old");
  Storage.rename(article("26", "one").c_str(), "/old/one.epub");
  fullCard();
  shelf->moved(article("26", "one"), "/old/one.epub");
  EXPECT_EQ(stateOf("/old/one.epub"), PieceState::Dropped);
  // There is room again.
  shelf->drop(article("26", "three"));
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"four", "five"}));
  EXPECT_EQ(stateOf("/old/one.epub"), PieceState::Dropped);
}

TEST_F(Shelf, AFinishedPieceThatCrossPointOpenedAgainIsRead) {
  addMagazine({{"26", {{"one", "Cities"}, {"two", ""}}}});
  const std::string path = article("26", "one");
  leaveAtTheEnd(path);
  shelf->finish(path);
  // Here the reader went back to a passage, and slept there.
  leaveOn(path, 4, 10);
  EXPECT_FALSE(home().open);
  restart();
  EXPECT_FALSE(home().open);
  EXPECT_NE(read(STATES).find("Cities"), std::string::npos);
  // Then plain CrossPoint, which leaves nothing but its own files, went on to another page.
  fake::positions[path].page = 3;
  restart();
  const LampHome loaded = home();
  ASSERT_TRUE(loaded.open);
  EXPECT_EQ(loaded.open->path, path);
  restart();
  EXPECT_TRUE(home().open);
}

TEST_F(Shelf, AChosenPieceThatWasReadElsewhereLeavesNext) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}}}});
  write("/Books/Old.epub", "book");
  leaveAtTheEnd("/Books/Old.epub");
  shelf->readNext(article("26", "two"));
  shelf->readNext("/Books/Old.epub");  // once more, on purpose
  EXPECT_EQ(nextTitles(), (Titles{"two", "Old", "one"}));
  leaveAtTheEnd(article("26", "two"));
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"Old", "one"}));
  EXPECT_EQ(read(NEXT).find("two"), std::string::npos);
}

TEST_F(Shelf, BackIssuesFillTheRowsThatNothingElseFills) {
  addMagazine({{"26", {{"one", ""}}},
               {"25", {{"a", ""}, {"b", ""}, {"c", ""}}},
               {"24", {{"d", ""}, {"e", ""}}},
               {"23", {{"f", ""}}}});
  shelf->finish(article("26", "one"));
  EXPECT_EQ(nextTitles(), (Titles{"a", "d", "f", "b"}));
  fake::add("/Books/Ship.epub", "book", stamp(2026, 1, 1));
  EXPECT_EQ(nextTitles(), (Titles{"a", "Ship", "d", "f"}));
  shelf->notNow(article("25", "a"));
  EXPECT_EQ(nextTitles(), (Titles{"d", "Ship", "f", "b"}));
}

TEST_F(Shelf, FilesOfAnotherShapeAreSetAside) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}}}});
  write(STATES, "5");
  write(NEXT, R"("text")");
  write("/.crosspoint/lamplight/pace.json", "[300]");
  shelf->drop(article("26", "one"));
  LampPiece piece;
  ASSERT_TRUE(shelf->describe(article("26", "two"), piece));
  shelf->timeLeft(piece);
  for (const char* name : {"states", "next", "pace"}) {
    EXPECT_TRUE(Storage.exists((std::string("/.crosspoint/lamplight/") + name + ".json.bad").c_str())) << name;
  }
  restart();
  EXPECT_EQ(nextTitles(), (Titles{"two"}));
}

// What the contents screens list

Titles titlesOf(LampShelf& shelf, const PieceFilter& filter) {
  PieceList list;
  list.load(shelf, filter);
  Titles titles;
  for (const LampPiece& piece : list.page(shelf, 0, 100)) titles.push_back(piece.title);
  return titles;
}

TEST_F(Shelf, AnIssueKeepsTheOrderOfItsEditors) {
  addMagazine({{"26", {{"b", "Cities"}, {"a", "Energy"}, {"c", ""}}}, {"25", {{"old", "Cities"}}}});
  shelf->drop(article("26", "a"));
  EXPECT_EQ(titlesOf(*shelf, {0, "26", "", ""}), (Titles{"b", "a", "c"}));
  EXPECT_EQ(titlesOf(*shelf, {0, "24", "", ""}), Titles{});
}

TEST_F(Shelf, ATopicRunsThroughAllIssuesAndEndsWithWhatWasDropped) {
  addMagazine({{"26", {{"b", "Cities"}, {"a", "Energy"}}}, {"25", {{"x", "Cities"}, {"y", "Cities"}}}});
  shelf->drop(article("26", "b"));
  EXPECT_EQ(titlesOf(*shelf, {0, "", "", "Cities"}), (Titles{"x", "y", "b"}));
  EXPECT_EQ(PieceList::topics(shelf->sources()[0]), (Titles{"Cities", "Energy"}));
}

TEST_F(Shelf, NotesOfAllSetsAreOneListNewestFirst) {
  const auto set = [](const std::string& key, const std::string& name, const std::string& day) {
    write(std::string(WIP) + "/.catalog/" + key + ".json",
          R"({"version":2,"key":")" + key + R"(","pieces":[{"file":")" + name + R"(.epub","title":")" + name +
              R"(","published":")" + day + R"("}]})");
  };
  set("notes", "early", "2024-01-05");
  set("nop", "late", "2025-01-05");
  set("26", "article", "2026-01-05");
  write(
      std::string(WIP) + "/.catalog/index.json",
      R"({"version":2,"issues":[{"key":"26","kind":"issue"},{"key":"notes","kind":"notes"},{"key":"nop","kind":"notes"}]})");
  EXPECT_EQ(titlesOf(*shelf, {0, "", "notes", ""}), (Titles{"late", "early"}));
}

TEST_F(Shelf, BooksGoFromOpenToFinishedAndThenDropped) {
  fake::add("/Books/finished.epub", "book", stamp(2026, 12, 22));
  fake::add("/Books/old.epub", "book", stamp(2026, 1, 5));
  fake::add("/Books/new.epub", "book", stamp(2026, 12, 20));
  fake::add("/Books/open.epub", "book", stamp(2026, 2, 5));
  fake::add("/Books/dropped.epub", "book", stamp(2026, 12, 21));
  leaveInside("/Books/open.epub");
  shelf->finish("/Books/finished.epub");
  shelf->drop("/Books/dropped.epub");
  EXPECT_EQ(titlesOf(*shelf, {1, "", "", ""}), (Titles{"open", "new", "old", "finished", "dropped"}));

  PieceList list;
  list.load(*shelf, {1, "", "", ""});
  const std::vector<LampPiece> last = list.page(*shelf, 4, 1);
  ASSERT_EQ(last.size(), 1u);
  EXPECT_EQ(last[0].state, PieceState::Dropped);
}

TEST_F(Shelf, AFolderThatDoesNotFitInMemoryIsAnEmptyList) {
  fake::add("/Books/one.epub", "book", stamp(2026, 12, 22));
  PieceList list;
  // No room for the list, then none for the buffer it reads the folder with.
  for (const int allocation : {0, 1}) {
    fake::failAlloc = allocation;
    list.load(*shelf, {1, "", "", ""});
    EXPECT_EQ(list.size(), 0u);
    EXPECT_TRUE(list.page(*shelf, 0, 5).empty());
  }

  list.load(*shelf, {1, "", "", ""});
  EXPECT_EQ(list.size(), 1u);
}

TEST_F(Shelf, TheLastLessonOfADayComesFirst) {
  write(
      "/Lessons/.catalog/all.json",
      R"({"version":2,"key":"all","pieces":[{"file":"1.epub","title":"one","added":"2026-12-01"},)"
      R"({"file":"2.epub","title":"two","added":"2026-12-05"},{"file":"3.epub","title":"three","added":"2026-12-05"}]})");
  write("/Lessons/.catalog/index.json", R"({"version":2,"issues":[{"key":"all","kind":"lessons"}]})");
  EXPECT_EQ(titlesOf(*shelf, {2, "", "", ""}), (Titles{"three", "two", "one"}));
  shelf->drop("/Lessons/3.epub");
  EXPECT_EQ(titlesOf(*shelf, {2, "", "", ""}), (Titles{"two", "one", "three"}));
}

TEST_F(Shelf, APieceMarkedAsReadInTheMiddleStaysReadAndKeepsItsPlace) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}}}});
  const std::string path = article("26", "one");
  leaveInside(path);
  RECENT_BOOKS.books = {{path}};
  shelf->finish(path);
  LampHome home;
  shelf->loadHome(home);
  EXPECT_EQ(home.open, nullptr);
  EXPECT_EQ(shelf->stateOf(path, false, 0), PieceState::Finished);
  shelf->unread(path);
  EXPECT_EQ(shelf->stateOf(path, false, 0), PieceState::Reading);
}

TEST_F(Shelf, APieceReadToItsEndCanBeUnread) {
  addMagazine({{"26", {{"one", ""}}}});
  const std::string path = article("26", "one");
  leaveAtTheEnd(path);
  shelf->finish(path);
  shelf->unread(path);
  EXPECT_EQ(shelf->stateOf(path, false, 0), PieceState::Shelf);
  // Back from Finis, it stands on its last page.
  leaveOn(path, 9, 10);
  shelf->finish(path);
  shelf->unread(path);
  EXPECT_EQ(shelf->stateOf(path, false, 0), PieceState::Shelf);
}

TEST_F(Shelf, TellsThePlaceInNext) {
  addMagazine({{"26", {{"one", ""}, {"two", ""}}}});
  shelf->readNext(article("26", "two"));
  shelf->readNext(article("26", "one"));
  EXPECT_EQ(shelf->placeInNext(article("26", "two")), 1u);
  EXPECT_EQ(shelf->placeInNext(article("26", "one")), 2u);
  shelf->notNow(article("26", "two"));
  EXPECT_EQ(shelf->placeInNext(article("26", "two")), 0u);
}

TEST_F(Shelf, KnowsTheIssuesThatAreOpen) {
  addMagazine({{"26", {{"one", ""}}}, {"25", {{"two", ""}}}, {"24", {{"three", ""}}}});
  leaveInside(article("25", "two"));
  leaveInside(article("24", "three"));
  shelf->finish(article("24", "three"));
  EXPECT_EQ(shelf->openIssues(0), Titles{"25"});
}

}  // namespace
