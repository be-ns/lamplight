#include <gtest/gtest.h>

#include "lamplight/TitleLines.h"

using lamplight::breakTitle;
using Lines = std::vector<std::string>;

namespace {

// Every character is ten pixels wide.
int measure(const std::string& line) { return static_cast<int>(line.size()) * 10; }

Lines broken(const std::string& text, const int letters, const size_t lines) {
  return breakTitle(text, letters * 10, lines, measure).lines;
}

TEST(TitleLines, KeepsAShortTitleOnOneLine) { EXPECT_EQ(broken("Salt", 20, 3), Lines{"Salt"}); }

TEST(TitleLines, MakesTwoLinesEven) {
  // Filling the first line would leave "stairs" alone.
  EXPECT_EQ(broken("Why towns forgot how to build stairs", 30, 2), (Lines{"Why towns forgot", "how to build stairs"}));
}

TEST(TitleLines, NeverEndsALineWithASmallWord) {
  EXPECT_EQ(broken("The price of bridges", 14, 2), (Lines{"The price", "of bridges"}));
  EXPECT_EQ(broken("A history of The elevator", 20, 2), (Lines{"A history", "of The elevator"}));
}

TEST(TitleLines, BreaksBeforeANewPartWhenBothBreaksAreAboutAsEven) {
  EXPECT_EQ(broken("Small towns run on old tin", 24, 2), (Lines{"Small towns run", "on old tin"}));
  EXPECT_EQ(broken("Salt of the far northern harbors", 24, 2), (Lines{"Salt of the far", "northern harbors"}));
}

TEST(TitleLines, UsesTheFewestLines) {
  EXPECT_EQ(broken("one two three four", 9, 3).size(), 3u);
  EXPECT_EQ(broken("one two three four", 10, 3).size(), 2u);
}

TEST(TitleLines, SaysWhenTheEndIsMissing) {
  const auto title = breakTitle("one two three four five six seven", 90, 2, measure);
  EXPECT_FALSE(title.whole);
  EXPECT_EQ(title.lines, (Lines{"one two", "three four five six seven"}));
}

TEST(TitleLines, AWordWiderThanTheLineStandsAlone) {
  EXPECT_EQ(broken("an incomprehensibility today", 12, 3), (Lines{"an", "incomprehensibility", "today"}));
}

TEST(TitleLines, SpacesAndEmptyTitles) {
  EXPECT_EQ(broken("  two \n words ", 20, 2), Lines{"two words"});
  EXPECT_TRUE(broken("   ", 20, 2).empty());
  EXPECT_TRUE(broken("word", 20, 0).empty());
}

// The text up to the end of each sentence, one after the other.
Lines sentences(const std::string& text) {
  Lines beginnings;
  size_t from = 0;
  for (const size_t end : lamplight::sentenceEnds(text)) {
    beginnings.push_back(text.substr(from, end - from));
    from = end + 1;
  }
  return beginnings;
}

TEST(SentenceEnds, FindsFullSentences) {
  EXPECT_EQ(sentences("Salt was money. Who paid? The harbor did!"),
            (Lines{"Salt was money.", "Who paid?", "The harbor did!"}));
  EXPECT_EQ(sentences("She said \"No light.\" He stayed (alone.) The rest"),
            (Lines{"She said \"No light.\"", "He stayed (alone.)"}));
  EXPECT_EQ(sentences("Er sagte: »Licht.« “So be it.” Then"), (Lines{"Er sagte: »Licht.«", "“So be it.”"}));
  EXPECT_EQ(sentences("Er sagte: „Licht.“ Dann"), (Lines{"Er sagte: „Licht.“"}));
  EXPECT_TRUE(sentences("No end in sight").empty());
  EXPECT_TRUE(sentences("").empty());
}

TEST(SentenceEnds, AFullStopAfterAShortFormEndsNothing) {
  EXPECT_EQ(sentences("Dr. J. Quill and Mr. Hale met in St. Ives. They"),
            (Lines{"Dr. J. Quill and Mr. Hale met in St. Ives."}));
  EXPECT_EQ(sentences("The U.S. Navy left approx. half behind. It"),
            (Lines{"The U.S. Navy left approx. half behind."}));
}

}  // namespace
