#include <gtest/gtest.h>

#include "lamplight/Folio.h"

using lamplight::ChapterRef;
using lamplight::Folio;
using lamplight::nextChapter;
using lamplight::TimeLeft;
using Unit = TimeLeft::Unit;

namespace {

size_t next(const std::vector<ChapterRef>& entries, const size_t from) {
  return nextChapter(from, entries.size(), [&](const size_t i) { return entries[i]; });
}

TEST(Folio, AChapterEndsAtTheNextFile) {
  EXPECT_EQ(next({{1, 1}, {2, 1}, {3, 1}}, 0), 1u);
  EXPECT_EQ(next({{1, 1}, {2, 1}, {3, 1}}, 2), 3u);
}

TEST(Folio, PartsOfAChapterBelongToIt) { EXPECT_EQ(next({{1, 1}, {1, 2}, {1, 2}, {1, 1}, {2, 1}}, 0), 3u); }

TEST(Folio, APartEndsWhereItsFirstChapterStarts) { EXPECT_EQ(next({{1, 1}, {2, 2}, {3, 2}}, 0), 1u); }

int firstText(const std::vector<size_t>& sizes) {
  return lamplight::firstTextFile(static_cast<int>(sizes.size()), [&](const int i) { return sizes[i]; });
}

TEST(FirstPage, IsAfterTheCoverAndTheTitlePage) { EXPECT_EQ(firstText({510, 890, 24000, 31000}), 2); }

TEST(FirstPage, IsAfterTheTitleOfAShortText) { EXPECT_EQ(firstText({300, 1400}), 1); }

TEST(FirstPage, IsTheFirstFileOfABookOfPictures) { EXPECT_EQ(firstText({400, 410, 390, 400}), 0); }

TEST(FirstPage, IsNeverPastTheEnd) {
  EXPECT_EQ(firstText({}), 0);
  EXPECT_EQ(firstText({200}), 0);
}

TEST(FirstPage, StaysOnALongFirstFile) { EXPECT_EQ(firstText({5200, 90000}), 0); }

size_t start(const std::vector<ChapterRef>& entries, const size_t entry) {
  return lamplight::chapterStart(entry, [&](const size_t i) { return entries[i]; });
}

TEST(Folio, FindsWhereAChapterStarts) {
  const std::vector<ChapterRef> entries{{1, 1}, {1, 2}, {1, 3}, {1, 1}, {1, 2}, {2, 1}, {3, 2}};
  EXPECT_EQ(start(entries, 2), 0u);
  EXPECT_EQ(start(entries, 4), 3u);
  EXPECT_EQ(start(entries, 3), 3u);
  EXPECT_EQ(start(entries, 6), 6u);
}

TEST(Folio, APlaceInTheTextIsOnOnePage) {
  Folio folio;
  folio.textStart = 0.2f;
  folio.textEnd = 0.7f;
  int found = 0;
  for (int page = 0; page < 7; ++page) {
    folio.pageStart = 0.2f + 0.5f * static_cast<float>(page) / 7;
    folio.pageEnd = 0.2f + 0.5f * static_cast<float>(page + 1) / 7;
    if (folio.holds(0.5f)) {
      ++found;
      EXPECT_EQ(page, 3);
    }
  }
  EXPECT_EQ(found, 1);
}

TEST(Folio, TellsTheTimeToTheEndOfTheChapter) {
  Folio folio;
  folio.pageStart = 0.5f;
  folio.pageEnd = 0.501f;
  folio.chapterEnd = 0.6f;
  EXPECT_EQ(folio.leftInChapter(100000, 200), (TimeLeft{Unit::Minutes, 50}));
  folio.pageStart = 0.598f;
  folio.pageEnd = 0.599f;
  EXPECT_EQ(folio.leftInChapter(100000, 200), (TimeLeft{Unit::LastPage, 0}));
}

TEST(Folio, NeverSaysNoMinutes) {
  Folio folio;
  folio.pageStart = 0.96f;
  folio.pageEnd = 0.97f;
  EXPECT_EQ(folio.leftInChapter(200, 230), (TimeLeft{Unit::Minutes, 1}));
}

TEST(Folio, KnowsThePagesAfterTheText) {
  Folio folio;
  folio.textEnd = 0.6f;
  folio.pageStart = 0.59f;
  EXPECT_FALSE(folio.pastText());
  folio.pageStart = 0.6f;
  EXPECT_TRUE(folio.pastText());
}

TEST(Folio, TheRuleCoversOnlyTheText) {
  Folio folio;
  folio.textStart = 0.2f;
  folio.textEnd = 0.7f;
  EXPECT_EQ(folio.along(0.1f, 424), 0);
  EXPECT_EQ(folio.along(0.45f, 424), 212);
  EXPECT_EQ(folio.along(0.9f, 424), 424);
}

TEST(Folio, JointsStayApartAndOffTheEnds) {
  Folio folio;
  folio.nodes = {0.0f, 0.01f, 0.25f, 0.26f, 0.5f, 0.995f};
  EXPECT_EQ(folio.joints(400), (std::vector<int>{100, 200}));
}

TEST(Folio, ManySectionsShowNoJoints) {
  Folio folio;
  for (int i = 0; i < 13; ++i) folio.nodes.push_back(static_cast<float>(i) / 13);
  EXPECT_TRUE(folio.joints(400).empty());
  folio.pageEnd = 1;
  EXPECT_FALSE(folio.startsSection());
  folio.nodes.pop_back();
  EXPECT_FALSE(folio.joints(400).empty());
  EXPECT_TRUE(folio.startsSection());
}

TEST(Folio, OnePageStartsASection) {
  Folio folio;
  folio.nodes = {0.0f, 0.5f};
  // Pages of a long book, each shorter than a pixel of the rule.
  constexpr int PAGES = 1000;
  std::vector<int> found;
  for (int page = 0; page < PAGES; ++page) {
    folio.pageStart = static_cast<float>(page) / PAGES;
    folio.pageEnd = static_cast<float>(page + 1) / PAGES;
    if (folio.startsSection()) found.push_back(page);
  }
  EXPECT_EQ(found, std::vector<int>{500});
}

}  // namespace
