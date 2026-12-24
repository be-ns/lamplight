#include <Epub/LampLayout.h>
#include <Utf8.h>
#include <builtinFonts/notosans_14_regular.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>

#include "../../src/clippings/ClippingText.h"
#include "EpdFont.h"

namespace {

constexpr uint32_t INVISIBLE[] = {0x200B, 0x200C, 0x200D, 0x200E, 0x200F, 0x202A, 0x202B, 0x202C, 0x202D,
                                  0x202E, 0x2060, 0x2066, 0x2067, 0x2068, 0x2069, 0xFE0E, 0xFE0F, 0xFEFF};

// The fonts on the card know letters, hyphen-minus and spaces, and the box for all the rest.
struct CardFont {
  EpdGlyph glyphs[5] = {
      {0, 0, 100, 0, 0, 0, 0},     // space
      {5, 2, 90, 1, 8, 0, 0},      // -
      {10, 12, 160, 1, 12, 0, 0},  // a
      {0, 0, 60, 0, 0, 0, 0},      // thin space
      {20, 20, 300, 1, 16, 0, 0},  // the box
  };
  EpdUnicodeInterval intervals[5] = {
      {' ', ' ', 0}, {'-', '-', 1}, {'a', 'a', 2}, {0x2009, 0x2009, 3}, {0xFFFD, 0xFFFD, 4}};
  EpdFontData data;
  CardFont() {
    std::memset(static_cast<void*>(&data), 0, sizeof(data));
    data.glyph = glyphs;
    data.intervals = intervals;
    data.intervalCount = 5;
  }
};

EpdGlyph glyphOf(const EpdFont& font, const uint32_t cp) {
  EpdGlyph scratch{};
  const EpdGlyph* glyph = font.getGlyphMetrics(cp, scratch);
  EXPECT_NE(glyph, nullptr);
  return glyph ? *glyph : EpdGlyph{};
}

void expectNothing(const EpdFont& font, const char* name) {
  for (const uint32_t cp : INVISIBLE) {
    const EpdGlyph glyph = glyphOf(font, cp);
    EXPECT_EQ(glyph.width, 0) << name << " " << std::hex << cp;
    EXPECT_EQ(glyph.height, 0) << name << " " << std::hex << cp;
    EXPECT_EQ(glyph.advanceX, 0) << name << " " << std::hex << cp;
    EXPECT_TRUE(font.hasCodepoint(cp)) << "or another font would be asked for " << std::hex << cp;
  }
}

}  // namespace

// Titles, contents and the dictionary draw text as it comes.
TEST(InvisibleGlyphs, NoFontDrawsThem) {
  const CardFont card;
  expectNothing(EpdFont(&card.data), "card");
  expectNothing(EpdFont(&notosans_14_regular), "built-in");
}

// The unseen signs of mathematics (a built-in font has wide blanks for them), the other
// selectors of a variant, and tags.
TEST(InvisibleGlyphs, NorTheRarerOnes) {
  const CardFont card;
  const EpdFont fonts[] = {EpdFont(&card.data), EpdFont(&notosans_14_regular)};
  for (const EpdFont& font : fonts) {
    for (const uint32_t cp :
         {0x2061u, 0x2062u, 0x2063u, 0x2064u, 0x206Au, 0x206Fu, 0xFE00u, 0xE0001u, 0xE007Fu, 0xE0100u}) {
      const EpdGlyph glyph = glyphOf(font, cp);
      EXPECT_EQ(glyph.width, 0) << std::hex << cp;
      EXPECT_EQ(glyph.advanceX, 0) << std::hex << cp;
      EXPECT_TRUE(font.hasCodepoint(cp)) << std::hex << cp;
    }
  }
}

TEST(InvisibleGlyphs, NoBreakCharactersLookLikeTheOrdinaryOnes) {
  const CardFont card;
  const EpdFont font(&card.data);
  EXPECT_EQ(glyphOf(font, 0x2011).width, 5);
  EXPECT_EQ(glyphOf(font, 0x2011).advanceX, 90);
  EXPECT_EQ(glyphOf(font, 0x202F).width, 0);
  EXPECT_EQ(glyphOf(font, 0x202F).advanceX, 60);
  EXPECT_EQ(glyphOf(font, 0x4E00).width, 20) << "other unknown characters still show";
}

TEST(InvisibleGlyphs, SafeModeDrawsWhatTheFontHolds) {
  const CardFont card;
  const EpdFont font(&card.data);
  lamplight::layoutOn = false;
  for (const uint32_t cp : INVISIBLE) EXPECT_EQ(glyphOf(font, cp).width, 20);
  EXPECT_EQ(glyphOf(font, 0x2011).width, 20);
  EXPECT_FALSE(font.hasCodepoint(0x2060));
  lamplight::layoutOn = true;
}

TEST(InvisibleGlyphs, ANarrowSpaceIsNoWordToSelect) {
  EXPECT_FALSE(clippingText::hasVisibleText("\u202F"));
  EXPECT_FALSE(clippingText::hasVisibleText(" "));
  EXPECT_TRUE(clippingText::hasVisibleText("a"));
  EXPECT_TRUE(clippingText::hasVisibleText("—"));
}
