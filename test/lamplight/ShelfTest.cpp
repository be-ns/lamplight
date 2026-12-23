#include <gtest/gtest.h>

#include "lamplight/Shelf.h"
#include "lamplight/TextPlace.h"

using namespace lamplight;

namespace {

constexpr Day NOW = 20810;

TEST(PieceStates, DroppedAndFinishedWinOverProgress) {
  EXPECT_EQ(stateOf({.finished = true, .dropped = true, .started = true}, NOW), PieceState::Dropped);
  EXPECT_EQ(stateOf({.finished = true, .started = true}, NOW), PieceState::Finished);
  EXPECT_EQ(stateOf({.started = true, .isNew = true}, NOW), PieceState::Reading);
}

TEST(PieceStates, NewGrowsOldAfterThirtyDays) {
  EXPECT_EQ(stateOf({.isNew = true, .added = NOW - 30}, NOW), PieceState::New);
  EXPECT_EQ(stateOf({.isNew = true, .added = NOW - 31}, NOW), PieceState::Shelf);
  EXPECT_EQ(stateOf({.isNew = false, .added = NOW}, NOW), PieceState::Shelf);
}

TEST(PieceStates, NothingGrowsOldWithoutAClock) {
  EXPECT_EQ(stateOf({.isNew = true, .added = 1}, 0), PieceState::New);
  EXPECT_EQ(stateOf({.isNew = true, .added = 0}, NOW), PieceState::New);
}

TEST(TimeLeftRules, CountsMinutesThenHours) {
  using Unit = TimeLeft::Unit;
  EXPECT_EQ(timeFor(3220, 230), (TimeLeft{Unit::Minutes, 14}));
  EXPECT_EQ(timeFor(100, 230), (TimeLeft{Unit::Minutes, 1}));
  EXPECT_EQ(timeFor(0, 230), (TimeLeft{Unit::Minutes, 1}));
  EXPECT_EQ(timeFor(230 * 89, 230), (TimeLeft{Unit::Minutes, 89}));
  EXPECT_EQ(timeFor(20631, 230), (TimeLeft{Unit::Hours, 2}));  // 89.7 minutes
  EXPECT_EQ(timeFor(230 * 90, 230), (TimeLeft{Unit::Hours, 2}));
  EXPECT_EQ(timeFor(230 * 149, 230), (TimeLeft{Unit::Hours, 2}));
  EXPECT_EQ(timeFor(230 * 150, 230), (TimeLeft{Unit::Hours, 3}));
  EXPECT_EQ(timeFor(230 * 600, 230), (TimeLeft{Unit::Hours, 10}));
}

TEST(TimeLeftRules, RoundsUpLikeTheOpenerThatPressPrints) {
  // tools/press/words.py: max(1, ceil(words / 230))
  for (const auto& [words, minutes] : {std::pair{230, 1}, {231, 2}, {304, 2}, {345, 2}, {460, 2}, {461, 3}}) {
    EXPECT_EQ(timeFor(words, 230), (TimeLeft{TimeLeft::Unit::Minutes, static_cast<uint16_t>(minutes)})) << words;
  }
}

TEST(TimeLeftRules, NeverGrowsWhileReading) {
  TimeLeft before = timeFor(40000, 230);
  for (uint32_t words = 40000; words > 0; --words) {
    const TimeLeft left = timeFor(words, 230);
    const auto minutes = [](const TimeLeft& t) { return t.count * (t.unit == TimeLeft::Unit::Hours ? 60 : 1); };
    ASSERT_LE(minutes(left), minutes(before)) << words;
    before = left;
  }
}

TEST(TimeLeftRules, SurvivesNonsense) {
  EXPECT_EQ(timeFor(UINT32_MAX, 0), (TimeLeft{TimeLeft::Unit::Hours, 9999}));
  EXPECT_EQ(timeLeft(UINT32_MAX, TextPlace{}, 1).unit, TimeLeft::Unit::Hours);
}

TEST(TimeLeftRules, BytesStandInForWords) {
  EXPECT_EQ(timeFor(wordsInBytes(1650 * 20), START_PACE), (TimeLeft{TimeLeft::Unit::Minutes, 20}));
  EXPECT_EQ(wordsInBytes(UINT32_MAX), 598692410u);  // 4294967295 * 230 / 1650, no overflow
}

// A book as Epub gives it.
struct Files {
  struct Item {
    std::string href;
    size_t until = 0;
  };
  std::vector<Item> items;
  int getSpineItemsCount() const { return static_cast<int>(items.size()); }
  Item getSpineItem(const int i) const { return items[static_cast<size_t>(i)]; }
  size_t getCumulativeSpineItemSize(const int i) const { return items[static_cast<size_t>(i)].until; }
  PageRef at(const int file, const int page, const int pages) const {
    const auto until = [this](const int i) { return i < 0 ? 0 : static_cast<uint32_t>(getCumulativeSpineItemSize(i)); };
    return {file, page, pages, until(file - 1), until(file)};
  }
};

const Files ARTICLE{{{"OEBPS/opener.xhtml", 1000}, {"OEBPS/text.xhtml", 11000}, {"OEBPS/sources.xhtml", 31000}}};

TEST(PlacesInText, AnArticleIsOnlyItsText) {
  const TextRange text = textOf(ARTICLE, true);
  EXPECT_EQ(text.first, 1);
  EXPECT_EQ(text.last, 1);
  EXPECT_EQ(placeOf(ARTICLE.at(0, 1, 2), text).end, 0);
  const TextPlace fifth = placeOf(ARTICLE.at(1, 4, 10), text);
  EXPECT_FLOAT_EQ(fifth.start, 0.4f);
  EXPECT_FLOAT_EQ(fifth.end, 0.5f);
  EXPECT_FALSE(fifth.lastPage);
  EXPECT_EQ(timeLeft(2300, fifth, 230), (TimeLeft{TimeLeft::Unit::Minutes, 6}));
  EXPECT_FLOAT_EQ(placeOf(ARTICLE.at(2, 0, 5), text).start, 1);
  // Not from press: the longest file.
  EXPECT_EQ(textOf(Files{{{"a.xhtml", 100}, {"b.xhtml", 5000}, {"c.xhtml", 5100}}}, true).first, 1);
  EXPECT_EQ(textOf(ARTICLE, false).last, 2);
}

TEST(PlacesInText, TheLastPageHasFewerThanTwoAfterIt) {
  const TextRange text = textOf(ARTICLE, true);
  EXPECT_FALSE(placeOf(ARTICLE.at(1, 7, 10), text).lastPage);
  EXPECT_TRUE(placeOf(ARTICLE.at(1, 8, 10), text).lastPage);
  EXPECT_TRUE(placeOf(ARTICLE.at(1, 9, 10), text).lastPage);
  EXPECT_TRUE(placeOf(ARTICLE.at(1, 12, 10), text).lastPage);  // laid out again with fewer pages
  EXPECT_FALSE(placeOf(ARTICLE.at(1, 0, 0), text).lastPage);   // nobody counted the pages
}

// The lesson that press brings as an example: 304 words, and each file is one page.
TEST(PlacesInText, AShortLessonIsNotOnItsLastPageFromTheStart) {
  const Files lesson{{{"idea", 1000}, {"example", 2500}, {"question", 3000}, {"answer", 4000}, {"keep", 5000}}};
  const TextRange text = textOf(lesson, false);
  using Unit = TimeLeft::Unit;
  EXPECT_EQ(timeLeft(304, placeOf(lesson.at(1, 0, 1), text), 230), (TimeLeft{Unit::Minutes, 2}));  // 20 percent
  EXPECT_EQ(timeLeft(304, placeOf(lesson.at(2, 0, 1), text), 230), (TimeLeft{Unit::Minutes, 1}));  // 50 percent
  EXPECT_EQ(timeLeft(304, placeOf(lesson.at(3, 0, 1), text), 230), (TimeLeft{Unit::LastPage, 0}));
  EXPECT_EQ(timeLeft(304, placeOf(lesson.at(4, 0, 1), text), 230), (TimeLeft{Unit::LastPage, 0}));
}

TEST(PlacesInText, ALongFileAfterThisPageIsMoreThanOnePage) {
  const Files book{{{"one", 10000}, {"two", 30000}}};
  const TextRange text = textOf(book, false);
  EXPECT_FALSE(placeOf(book.at(0, 9, 10), text).lastPage);
  EXPECT_TRUE(placeOf(book.at(1, 19, 20), text).lastPage);
}

TEST(PaceRules, LearnsAfterFiveSittings) {
  Pace pace;
  for (int i = 0; i < 4; ++i) EXPECT_TRUE(pace.add(1800, 360));
  EXPECT_EQ(pace.wordsPerMinute(), START_PACE);
  EXPECT_FALSE(pace.add(1000, 179));
  EXPECT_FALSE(pace.add(0, 1000));
  EXPECT_EQ(pace.wordsPerMinute(), START_PACE);
  EXPECT_TRUE(pace.add(1800, 360));
  EXPECT_EQ(pace.wordsPerMinute(), 300);
  EXPECT_TRUE(pace.add(100000, 200));  // skimming once does not change it
  EXPECT_EQ(pace.wordsPerMinute(), 300);
}

TEST(PaceRules, StaysHumanAndShort) {
  Pace pace;
  for (int i = 0; i < 40; ++i) pace.add(UINT32_MAX, 180);
  EXPECT_EQ(pace.wordsPerMinute(), 500);
  EXPECT_EQ(pace.samples.size(), Pace::KEPT);
  for (int i = 0; i < 40; ++i) pace.add(1, 4000);
  EXPECT_EQ(pace.wordsPerMinute(), 120);
}

TEST(NextRules, HoldsFiveAndSaysWhatMovedOut) {
  NextList next;
  for (const char* path : {"a", "b", "c", "d", "e"}) EXPECT_EQ(next.add(path), "");
  EXPECT_EQ(next.add("b"), "");  // already in: keeps its place
  EXPECT_EQ(next.chosen, (std::vector<std::string>{"a", "b", "c", "d", "e"}));
  EXPECT_EQ(next.add("f"), "e");
  EXPECT_EQ(next.chosen, (std::vector<std::string>{"a", "b", "c", "d", "f"}));
}

TEST(NextRules, MovesToTheTop) {
  NextList next;
  for (const char* path : {"a", "b", "c", "d", "e"}) next.add(path);
  next.moveToTop("c");
  EXPECT_EQ(next.chosen, (std::vector<std::string>{"c", "a", "b", "d", "e"}));
  next.moveToTop("new");  // a piece that Lamplight offered becomes a chosen one
  EXPECT_EQ(next.chosen, (std::vector<std::string>{"new", "c", "a", "b", "d"}));
}

TEST(NextRules, NotNowHidesForAWeek) {
  NextList next;
  next.add("a");
  next.notNow("a", NOW);
  EXPECT_TRUE(next.chosen.empty());
  EXPECT_FALSE(next.wake(NOW + 6));
  EXPECT_TRUE(next.isSnoozed("a"));
  EXPECT_TRUE(next.wake(NOW + 7));
  EXPECT_FALSE(next.isSnoozed("a"));
}

TEST(NextRules, NotNowWithoutAClockCountsFromTheDayItIsSet) {
  NextList next;
  next.notNow("a", 0);
  EXPECT_FALSE(next.wake(0));
  EXPECT_TRUE(next.wake(NOW));
  EXPECT_TRUE(next.isSnoozed("a"));
  EXPECT_TRUE(next.wake(NOW + 7));
  EXPECT_FALSE(next.isSnoozed("a"));
}

TEST(NextRules, AWrongClockCannotHideAPieceForYears) {
  NextList next;
  next.notNow("a", NOW + 3650);
  EXPECT_TRUE(next.wake(NOW));
  EXPECT_TRUE(next.wake(NOW + 7));
  EXPECT_FALSE(next.isSnoozed("a"));
}

TEST(NextRules, ChoosingAPieceEndsNotNow) {
  NextList next;
  next.notNow("a", NOW);
  next.add("a");
  EXPECT_FALSE(next.isSnoozed("a"));
}

TEST(NextRules, FillsFromEachListInTurn) {
  std::vector<std::string> next = {"chosen"};
  fillNext(next, {{"issue1", "issue2"}, {"old"}, {"book"}}, 3);
  EXPECT_EQ(next, (std::vector<std::string>{"chosen", "issue1", "old"}));
  next = {};
  fillNext(next, {{"issue1", "issue2"}, {}, {"issue1", "book"}}, 3);
  EXPECT_EQ(next, (std::vector<std::string>{"issue1", "issue2", "book"}));
  next = {};
  fillNext(next, {{}, {}, {"only"}}, 3);
  EXPECT_EQ(next, (std::vector<std::string>{"only"}));
}

TEST(NextRules, FollowsMovedFilesAndFolders) {
  std::string path = "/Books/A/one.epub";
  EXPECT_FALSE(movePath(path, "/Book", "/X"));
  EXPECT_FALSE(movePath(path, "/Books/A/one.epub2", "/X"));
  EXPECT_TRUE(movePath(path, "/Books/A", "/Books/B"));
  EXPECT_EQ(path, "/Books/B/one.epub");
  EXPECT_TRUE(movePath(path, "/Books/B/one.epub", "/Books/two.epub"));
  EXPECT_EQ(path, "/Books/two.epub");
}

TEST(Dates, ReadsCatalogDates) {
  EXPECT_EQ(dayFrom("1970-01-02"), 1);
  EXPECT_EQ(dayFrom("2000-03-01"), 11017);
  EXPECT_EQ(dayFrom("2024-02-29T10:00"), 19782);
  EXPECT_EQ(dayFrom("2026-13-01"), 0);
  EXPECT_EQ(dayFrom("soon"), 0);
  EXPECT_EQ(dayFrom("20x6-01-01"), 0);
}

TEST(Dates, WritesThemBack) {
  for (Day day = 1; day < 60000; ++day) ASSERT_EQ(dayFrom(dateText(day)), day);
  EXPECT_EQ(dateText(19782), "2024-02-29");
  EXPECT_EQ(dateText(0), "");
}

TEST(Dates, ReadsFileDates) {
  EXPECT_EQ(dayFromFat(((46u << 9 | 12u << 5 | 23u) << 16) | 0x1234), dayFrom("2026-12-23"));
  EXPECT_EQ(dayFromFat(0), 0);
  EXPECT_EQ(dayFromFat(0xFFFFFFFF), 0);
}

TEST(Dates, WeeksTurnOnMonday) {
  const Day monday = dayFrom("2026-12-21");
  EXPECT_EQ(weekOf(monday) - weekOf(monday - 1), 1);
  EXPECT_EQ(weekOf(monday), weekOf(monday + 6));
  EXPECT_EQ(weekOf(0), 0);
}

}  // namespace
