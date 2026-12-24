#include <Epub/LampLayout.h>
#include <Utf8.h>
#include <gtest/gtest.h>

#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "EpdFont.h"
#include "EpdFontFamily.h"
#include "LampStandIn.h"

namespace {

using lamplight::StandIn;

// A font that has exactly these characters.
using Letters = std::set<uint32_t>;

bool has(const uint32_t cp, const void* letters) { return static_cast<const Letters*>(letters)->count(cp) > 0; }

std::vector<uint32_t> standIn(const uint32_t cp, const Letters& letters) {
  const StandIn found = lamplight::standInFor(cp, has, &letters);
  for (uint8_t i = 0; i < found.count; ++i) {
    EXPECT_TRUE(letters.count(found.cps[i])) << "U+" << std::hex << cp << " is written with U+" << found.cps[i];
  }
  return {found.cps, found.cps + found.count};
}

uint32_t single(const uint32_t cp, const Letters& letters) { return lamplight::singleStandInFor(cp, has, &letters); }

Letters ascii() {
  Letters letters;
  for (uint32_t cp = ' '; cp <= '~'; ++cp) letters.insert(cp);
  return letters;
}

Letters with(Letters letters, const std::initializer_list<uint32_t> more) {
  letters.insert(more);
  return letters;
}

using Cps = std::vector<uint32_t>;

// Every character that may have a stand-in, for the tests that walk all of them.
std::vector<uint32_t> candidates() {
  std::vector<uint32_t> all;
  for (uint32_t cp = 0x80; cp <= 0xFFFF; ++cp) {
    if (lamplight::mayHaveStandIn(cp)) all.push_back(cp);
  }
  return all;
}

// A font of one size for all its glyphs, as wide as the number of its place in `letters`.
struct TableFont {
  std::vector<EpdGlyph> glyphs;
  std::vector<EpdUnicodeInterval> intervals;
  EpdFontData data;
  explicit TableFont(const std::vector<uint32_t>& letters) {
    for (size_t i = 0; i < letters.size(); ++i) {
      glyphs.push_back({static_cast<uint8_t>(i + 1), 10, static_cast<uint16_t>(16 * (i + 1)), 0, 10, 0, 0});
      intervals.push_back({letters[i], letters[i], static_cast<uint32_t>(i)});
    }
    std::memset(static_cast<void*>(&data), 0, sizeof(data));
    data.glyph = glyphs.data();
    data.intervals = intervals.data();
    data.intervalCount = static_cast<uint32_t>(intervals.size());
  }
};

int widthOf(const EpdFont& font, const uint32_t cp) {
  EpdGlyph scratch{};
  const EpdGlyph* glyph = font.getGlyph(cp, scratch);
  return glyph ? glyph->width : -1;
}

std::string drawn(const EpdFontFamily& family, const std::string& text) {
  std::string buffer;
  return lamplight::withStandIns(text.c_str(), buffer, family, EpdFontFamily::REGULAR);
}

}  // namespace

TEST(StandIns, AFontThatHasTheCharacterIsNeverAsked) {
  // withStandIns() asks only for characters the font lacks; this is that question for all of them.
  Letters all = ascii();
  for (const uint32_t cp : candidates()) all.insert(cp);
  const std::vector<uint32_t> sorted(all.begin(), all.end());
  const TableFont table(sorted);
  const EpdFont font(&table.data);
  const EpdFontFamily family(15, &font);
  for (const char* text :
       {"21\u2103", "2\u2155", "well\u2011known", "\u1e34a", "e\ufb05", "a\u2003b", "10\u207b\u00b3"}) {
    std::string buffer;
    EXPECT_EQ(lamplight::withStandIns(text, buffer, family, EpdFontFamily::REGULAR), text);
  }
}

TEST(StandIns, HyphensAndDashes) {
  const Letters plain = ascii();
  EXPECT_EQ(standIn(0x2010, plain), Cps{'-'});
  EXPECT_EQ(standIn(0x2011, plain), Cps{'-'});
  EXPECT_EQ(standIn(0x2011, with(plain, {0x2010})), Cps{'-'}) << "like the other hyphens of the text";
  EXPECT_EQ(standIn(0x2212, plain), Cps{'-'});
  EXPECT_EQ(standIn(0x2212, with(plain, {0x2013})), Cps{0x2013}) << "the nearest dash the font has";
  EXPECT_EQ(standIn(0x2012, with(plain, {0x2013})), Cps{0x2013});
  EXPECT_EQ(standIn(0x207B, with(plain, {0x2013})), Cps{'-'}) << "a raised minus is short";
  EXPECT_EQ(standIn(0x2015, with(plain, {0x2014})), Cps{0x2014});
  EXPECT_EQ(standIn(0x2015, plain), Cps{}) << "no row of hyphens for a long dash";
}

TEST(StandIns, SignsWrittenWithLetters) {
  const Letters plain = ascii();
  EXPECT_EQ(standIn(0x2103, with(plain, {0x00B0})), (Cps{0x00B0, 'C'}));
  EXPECT_EQ(standIn(0x2109, with(plain, {0x00B0})), (Cps{0x00B0, 'F'}));
  EXPECT_EQ(standIn(0x2103, plain), Cps{}) << "a C alone would be another unit";
  EXPECT_EQ(standIn(0x2026, plain), (Cps{'.', '.', '.'}));
  EXPECT_EQ(standIn(0xFB03, plain), (Cps{'f', 'f', 'i'}));
  EXPECT_EQ(standIn(0xFB05, plain), (Cps{'s', 't'}));
  EXPECT_EQ(standIn(0x203C, plain), (Cps{'!', '!'}));
  EXPECT_EQ(standIn(0x212A, plain), Cps{'K'});
  EXPECT_EQ(standIn(0x2713, with(plain, {0x221A})), Cps{0x221A});
  EXPECT_EQ(standIn(0x2713, plain), Cps{}) << "nothing in ASCII says yes";
  // A part that the font lacks takes its own stand-in.
  EXPECT_EQ(standIn(0x0149, with(plain, {0x2019})), (Cps{0x2019, 'n'}));
  EXPECT_EQ(standIn(0x0149, plain), (Cps{'\'', 'n'}));
}

TEST(StandIns, SpacesStayBlank) {
  const Letters plain = ascii();
  for (const uint32_t space : {0x00A0, 0x2000, 0x2001, 0x2002, 0x2003, 0x2004, 0x2005, 0x2007, 0x205F, 0x3000}) {
    EXPECT_EQ(standIn(space, plain), Cps{' '}) << std::hex << space;
  }
  for (const uint32_t narrow : {0x2006, 0x2008, 0x200A, 0x202F}) {
    EXPECT_EQ(standIn(narrow, plain), Cps{' '}) << std::hex << narrow;
    EXPECT_EQ(standIn(narrow, with(plain, {0x2009})), Cps{0x2009}) << std::hex << narrow;
  }
}

TEST(StandIns, FractionsInSmallFiguresOrInDigits) {
  const Letters plain = ascii();
  Letters small = with(plain, {0x2044, 0x00B9, 0x00B2, 0x00B3});
  for (uint32_t cp = 0x2070; cp <= 0x2089; ++cp) small.insert(cp);

  StandIn fifth = lamplight::standInFor(0x2155, has, &small);
  EXPECT_EQ(Cps(fifth.cps, fifth.cps + fifth.count), (Cps{0x00B9, 0x2044, 0x2085}));
  EXPECT_FALSE(fifth.plainFraction);
  EXPECT_EQ(standIn(0x215E, small), (Cps{0x2077, 0x2044, 0x2088}));
  EXPECT_EQ(standIn(0x2154, small), (Cps{0x00B2, 0x2044, 0x2083}));
  EXPECT_EQ(standIn(0x2189, small), (Cps{0x2070, 0x2044, 0x2083}));
  EXPECT_EQ(standIn(0x2152, small), (Cps{0x00B9, 0x2044, 0x2081, 0x2080}));
  EXPECT_EQ(standIn(0x00BD, small), (Cps{0x00B9, 0x2044, 0x2082}));

  // One small figure missing: plain digits, with the fraction slash when the font has it.
  Letters noFive = small;
  noFive.erase(0x2085);
  fifth = lamplight::standInFor(0x2155, has, &noFive);
  EXPECT_EQ(Cps(fifth.cps, fifth.cps + fifth.count), (Cps{'1', 0x2044, '5'}));
  EXPECT_TRUE(fifth.plainFraction);
  EXPECT_EQ(standIn(0x2155, plain), (Cps{'1', '/', '5'}));
  EXPECT_EQ(standIn(0x2152, plain), (Cps{'1', '/', '1', '0'}));
  // Each fraction, written both ways, says the same number.
  const auto valueOf = [](const Cps& cps) {
    int numbers[2] = {0, 0};
    int part = 0;
    for (const uint32_t cp : cps) {
      if (cp == '/' || cp == 0x2044) {
        ++part;
        continue;
      }
      const int digit = cp == 0x00B9   ? 1
                        : cp == 0x00B2 ? 2
                        : cp == 0x00B3 ? 3
                        : cp >= 0x2080 ? cp - 0x2080
                        : cp >= 0x2070 ? cp - 0x2070
                                       : cp - '0';
      numbers[part] = numbers[part] * 10 + digit;
    }
    return std::pair<int, int>(numbers[0], numbers[1]);
  };
  const std::pair<uint32_t, std::pair<int, int>> fractions[] = {
      {0x00BC, {1, 4}},  {0x00BD, {1, 2}}, {0x00BE, {3, 4}}, {0x2150, {1, 7}}, {0x2151, {1, 9}},
      {0x2152, {1, 10}}, {0x2153, {1, 3}}, {0x2154, {2, 3}}, {0x2155, {1, 5}}, {0x2156, {2, 5}},
      {0x2157, {3, 5}},  {0x2158, {4, 5}}, {0x2159, {1, 6}}, {0x215A, {5, 6}}, {0x215B, {1, 8}},
      {0x215C, {3, 8}},  {0x215D, {5, 8}}, {0x215E, {7, 8}}, {0x2189, {0, 3}}};
  for (const auto& [cp, value] : fractions) {
    EXPECT_EQ(valueOf(standIn(cp, small)), value) << std::hex << cp;
    EXPECT_EQ(valueOf(standIn(cp, plain)), value) << std::hex << cp;
  }
}

TEST(StandIns, ALetterKeepsTheMarksTheFontCanSet) {
  const Letters plain = ascii();
  // U+1E34 and U+1E35, the letters of the finding.
  EXPECT_EQ(standIn(0x1E34, plain), Cps{'K'});
  EXPECT_EQ(standIn(0x1E35, plain), Cps{'k'});
  EXPECT_EQ(standIn(0x1E34, with(plain, {0x0331})), (Cps{'K', 0x0331}));
  EXPECT_EQ(standIn(0x00E9, with(plain, {0x0301})), (Cps{'e', 0x0301}));
  // Two steps down: the nearest letter that the font has, and the marks from there.
  EXPECT_EQ(standIn(0x1EA4, with(plain, {0x00C2, 0x0301})), (Cps{0x00C2, 0x0301}));
  EXPECT_EQ(standIn(0x1EA4, with(plain, {0x0301, 0x0302})), (Cps{'A', 0x0302})) << "two marks above would overlap";
  EXPECT_EQ(standIn(0x1EAC, with(plain, {0x0302, 0x0323})), (Cps{'A', 0x0302, 0x0323})) << "one above, one below";
  EXPECT_EQ(standIn(0x1EAC, with(plain, {0x00C2, 0x0302, 0x0323})), (Cps{0x00C2, 0x0323}));
  // A horn and an ogonek hang on one side of the letter, where the renderer can't put them.
  EXPECT_EQ(standIn(0x01A1, with(plain, {0x031B})), Cps{'o'});
  EXPECT_EQ(standIn(0x0105, with(plain, {0x0328})), Cps{'a'});
  // Letters in their own right have no base letter.
  EXPECT_EQ(standIn(0x00F8, plain), Cps{});
  EXPECT_EQ(standIn(0x0142, plain), Cps{});
  // Greek too, when the font has the plain letter.
  EXPECT_EQ(standIn(0x03AC, with(plain, {0x03B1})), Cps{0x03B1});
  EXPECT_EQ(standIn(0x03AC, plain), Cps{});
}

TEST(StandIns, OtherScriptsKeepTheBox) {
  Letters letters = ascii();
  for (uint32_t cp = 0xA0; cp <= 0x17F; ++cp) letters.insert(cp);
  for (const uint32_t cp :
       {0x4E2Du, 0x6587u, 0x3042u, 0x30AFu, 0xAC00u, 0x1F600u, 0x2605u, 0x2500u, 0x0416u, 0x05D0u}) {
    EXPECT_EQ(standIn(cp, letters), Cps{}) << std::hex << cp;
    EXPECT_EQ(single(cp, letters), 0u) << std::hex << cp;
  }
  EXPECT_FALSE(lamplight::mayHaveStandIn(0x4E2D)) << "and no font is asked about each of them";
  EXPECT_FALSE(lamplight::mayHaveStandIn(0x0416));
  EXPECT_FALSE(lamplight::mayHaveStandIn('a'));
}

TEST(StandIns, OneGlyphWhereOnlyOneFits) {
  const Letters plain = ascii();
  EXPECT_EQ(single(0x2011, plain), static_cast<uint32_t>('-'));
  EXPECT_EQ(single(0x1E34, with(plain, {0x0331})), static_cast<uint32_t>('K')) << "the letter without its mark";
  EXPECT_EQ(single(0x2103, with(plain, {0x00B0})), 0u) << "two glyphs don't fit";
  EXPECT_EQ(single(0x2155, plain), 0u);
  EXPECT_EQ(single(0xFB01, plain), 0u);
}

TEST(StandIns, NothingStandsInForACharacterThatStandsIn) {
  // Whatever a font holds, an answer is made of its own characters, and asking again for one of
  // them is never needed. So drawing can't go in circles.
  const Letters fonts[] = {ascii(), with(ascii(), {0x2010, 0x2013, 0x2014, 0x2018, 0x2019, 0x2009, 0x00B7, 0x2022}),
                           with(ascii(), {0x00B0, 0x03B1, 0x03BC, 0x03A9, 0x00C5, 0x221A, 0x00D7, 0x2032, 0x2033})};
  for (const Letters& letters : fonts) {
    for (const uint32_t cp : candidates()) {
      if (letters.count(cp)) continue;
      for (const uint32_t part : standIn(cp, letters)) EXPECT_TRUE(letters.count(part)) << std::hex << cp;
    }
  }
}

// A font can have a letter and fail to load its glyph. The font then asks for the stand-in of
// the stand-in, and that must come to an end.
TEST(StandIns, AChainOfStandInsEnds) {
  Letters all = ascii();
  for (const uint32_t cp : candidates()) all.insert(cp);
  for (uint32_t cp = 0x0300; cp <= 0x036F; ++cp) all.erase(cp);
  for (const Letters& letters : {ascii(), all}) {
    for (uint32_t cp : candidates()) {
      int steps = 0;
      while ((cp = single(cp, letters)) != 0) ASSERT_LT(++steps, 4);
    }
  }
}

TEST(StandIns, TheTextIsChangedOnlyWhereTheFontLacksALetter) {
  std::vector<uint32_t> letters;
  for (uint32_t cp = ' '; cp <= '~'; ++cp) letters.push_back(cp);
  for (const uint32_t cp : {0x00B0u, 0x00E9u, 0x0331u, 0x2009u, 0x2013u, 0x2014u, 0xFFFDu}) letters.push_back(cp);
  const TableFont table(letters);
  const EpdFont font(&table.data);
  const EpdFontFamily family(15, &font);

  for (const char* same : {"", "lamp", "caf\u00e9", "one\u2014two", "\u4e2d\u6587", "a\u2060b", "\U0001F600"}) {
    std::string buffer;
    EXPECT_EQ(lamplight::withStandIns(same, buffer, family, EpdFontFamily::REGULAR), same) << same;
    EXPECT_TRUE(buffer.empty());
  }
  EXPECT_EQ(drawn(family, "well\u2011known"), "well-known");
  EXPECT_EQ(drawn(family, "21\u2103 and 70\u2109"), "21\u00b0C and 70\u00b0F");
  EXPECT_EQ(drawn(family, "\u1e34a\u1e35a"), "K\u0331ak\u0331a");
  EXPECT_EQ(drawn(family, "3\u22125"), "3\u20135");
  EXPECT_EQ(drawn(family, "\u4e2d\u2103\u6587"), "\u4e2d\u00b0C\u6587") << "the box stays for what has no stand-in";
  EXPECT_EQ(drawn(family, "e\ufb05"), "est");
  // A fraction in plain digits stands apart from the whole number before it.
  EXPECT_EQ(drawn(family, "\u2155"), "1/5");
  EXPECT_EQ(drawn(family, "2\u2155 cups"), "2\u20091/5 cups");
  EXPECT_EQ(drawn(family, "x\u2155"), "x1/5");
  // The buffer may hold the text itself, as after a change of direction.
  std::string text = "21\u2103";
  EXPECT_STREQ(lamplight::withStandIns(text.c_str(), text, family, EpdFontFamily::REGULAR), "21\u00b0C");
}

// Drop caps and other single letters ask the font itself. It measures and draws the same glyph.
TEST(StandIns, AFontHandsOutTheGlyphOfTheStandIn) {
  const TableFont table({' ', '-', 'K', 'k', 0x00B0, 0x0331, 0xFFFD});
  const EpdFont font(&table.data);
  const int box = widthOf(font, 0xFFFD);
  EXPECT_EQ(widthOf(font, 0x2011), widthOf(font, '-'));
  EXPECT_EQ(widthOf(font, 0x2010), widthOf(font, '-'));
  EXPECT_EQ(widthOf(font, 0x2212), widthOf(font, '-'));
  EXPECT_EQ(widthOf(font, 0x1E34), widthOf(font, 'K'));
  EXPECT_EQ(widthOf(font, 0x1E35), widthOf(font, 'k'));
  EXPECT_EQ(widthOf(font, 0x2003), widthOf(font, ' '));
  EXPECT_EQ(widthOf(font, 0x2103), box) << "one glyph can't be two";
  EXPECT_EQ(widthOf(font, 0x4E2D), box);
  EXPECT_EQ(widthOf(font, 0x1F600), box);
  EXPECT_FALSE(font.hasCodepoint(0x2011)) << "another font that has it is still asked first";

  EpdGlyph one{};
  EpdGlyph two{};
  const EpdGlyph* metrics = font.getGlyphMetrics(0x1E34, one);
  const EpdGlyph* glyph = font.getGlyph('K', two);
  ASSERT_NE(metrics, nullptr);
  ASSERT_NE(glyph, nullptr);
  EXPECT_EQ(metrics->advanceX, glyph->advanceX);
  EXPECT_EQ(metrics->width, glyph->width);
}

TEST(StandIns, SafeModeShowsTheBoxAsCrossPointDoes) {
  const TableFont table({' ', '-', 'K', 0x00B0, 0xFFFD});
  const EpdFont font(&table.data);
  const int box = widthOf(font, 0xFFFD);
  lamplight::layoutOn = false;
  EXPECT_EQ(widthOf(font, 0x2011), box);
  EXPECT_EQ(widthOf(font, 0x1E34), box);
  EXPECT_EQ(widthOf(font, 0x2003), box);
  lamplight::layoutOn = true;
  EXPECT_EQ(widthOf(font, 0x2011), widthOf(font, '-'));
}

TEST(StandIns, DecompositionGivesTheLetterAndItsMark) {
  uint32_t base = 0;
  uint32_t mark = 0;
  ASSERT_TRUE(utf8DecomposePair(0x1E34, base, mark));
  EXPECT_EQ(base, static_cast<uint32_t>('K'));
  EXPECT_EQ(mark, 0x0331u);
  ASSERT_TRUE(utf8DecomposePair(0x00C0, base, mark));
  EXPECT_EQ(mark, 0x0300u) << "not U+0340, which means the same";
  ASSERT_TRUE(utf8DecomposePair(0x1EA4, base, mark));
  EXPECT_EQ(base, 0x00C2u);
  EXPECT_EQ(mark, 0x0301u);
  EXPECT_FALSE(utf8DecomposePair('a', base, mark));
  EXPECT_FALSE(utf8DecomposePair(0x00F8, base, mark));
  // What it takes apart, composing puts together again.
  for (uint32_t cp = 0xC0; cp <= 0x1EFF; ++cp) {
    if (!utf8DecomposePair(cp, base, mark)) continue;
    std::string parts;
    utf8AppendCodepoint(base, parts);
    utf8AppendCodepoint(mark, parts);
    std::string whole;
    utf8AppendCodepoint(cp, whole);
    EXPECT_EQ(utf8ComposeNfc(parts), whole) << std::hex << cp;
    EXPECT_EQ(utf8DecomposedBase(cp), base) << std::hex << cp;
  }
}
