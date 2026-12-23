#include <gtest/gtest.h>

#include "src/lamplight/TitleStack.h"

using lamplight::stackTitle;
using lamplight::TitleStack;

namespace {
constexpr int WIDTH = 370;
constexpr int ROOM = 244;

// A capital is about as wide as 0.68 of its size, at 150 dpi.
int measure(const std::string& line, const int points) {
  int characters = 0;
  for (const char c : line) characters += (c & 0xC0) != 0x80;
  return characters * points * 17 / 12;
}

std::string shown(const TitleStack& stack) {
  std::string all;
  for (const auto& line : stack.lines) {
    all += (all.empty() ? "" : " | ") + std::to_string(line.points) + " " + line.text;
  }
  return all;
}

std::string shown(const std::string_view title, const int room = ROOM) {
  return shown(stackTitle(title, WIDTH, room, measure));
}
}  // namespace

TEST(TitleStack, WordsThatLeanOnTheNextAreSmall) {
  EXPECT_EQ(shown("THE LAMP AT THE PIER"), "15 THE | 46 LAMP | 15 AT THE | 46 PIER");
}

TEST(TitleStack, OneWordIsLarge) { EXPECT_EQ(shown("LIGHT"), "46 LIGHT"); }

TEST(TitleStack, WordsOfOneSizeShareALine) { EXPECT_EQ(shown("OLD OAK"), "46 OLD | 46 OAK"); }

TEST(TitleStack, AWordTooWideForTheLargestSizeIsSmaller) {
  EXPECT_EQ(shown("DEFENDING THE LIGHT"), "28 DEFENDING | 15 THE | 46 LIGHT");
  EXPECT_EQ(shown("THE CARTOGRAPHERS"), "15 THE | 18 CARTOGRAPHERS");
  EXPECT_EQ(shown("NIEDERSCHLAGSMESSUNG"), "28 NIEDERSC- | 28 HLAGSMES- | 28 SUNG");
}

TEST(TitleStack, ATitleOfSmallWordsOnlyIsLarge) { EXPECT_EQ(shown("TO BE OR"), "46 TO BE | 46 OR"); }

TEST(TitleStack, ManyWordsGoOneSizeDown) {
  const auto stack = stackTitle("A LAMP FOR WINTER EVENINGS", WIDTH, ROOM, measure);
  EXPECT_EQ(shown(stack), "15 A | 28 LAMP | 15 FOR | 28 WINTER | 28 EVENINGS");
  EXPECT_LE(stack.height(), ROOM);
}

TEST(TitleStack, ALongTitleIsSetInEvenLines) {
  const auto stack =
      stackTitle("WHAT THE KEEPER OF THE LAST LIGHTHOUSE WROTE DOWN EVERY EVENING", WIDTH, ROOM, measure);
  EXPECT_TRUE(stack.whole);
  EXPECT_LE(stack.height(), ROOM);
  for (const auto& line : stack.lines) {
    EXPECT_EQ(line.points, stack.lines[0].points);
    EXPECT_LE(measure(line.text, line.points), WIDTH);
  }
}

TEST(TitleStack, AnEndlessTitleSaysThatItsEndIsMissing) {
  std::string title;
  for (int i = 0; i < 40; ++i) title += "LANTERN ";
  const auto stack = stackTitle(title, WIDTH, ROOM, measure);
  EXPECT_FALSE(stack.whole);
  EXPECT_LE(stack.height(), ROOM);
}

TEST(TitleStack, AScriptWithoutSpacesBreaksBetweenCharacters) {
  std::string title;
  for (int i = 0; i < 24; ++i) title += "灯";
  const auto stack = stackTitle(title, WIDTH, ROOM, measure);
  EXPECT_TRUE(stack.whole);
  std::string joined;
  for (const auto& line : stack.lines) {
    EXPECT_LE(measure(line.text, line.points), WIDTH);
    joined += line.text;
  }
  EXPECT_EQ(joined, title);
}

TEST(TitleStack, NoTitleHasNoLines) { EXPECT_TRUE(stackTitle("  ", WIDTH, ROOM, measure).lines.empty()); }
