#include <EpdFont/LetterFit.h>
#include <gtest/gtest.h>

#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using freeink::font::FtFont;

TEST(LetterFit, RoundsTheDistanceBetweenCenters) {
  EXPECT_EQ(letterfit::shift(64, 640, 64, 640), 0);
  EXPECT_EQ(letterfit::shift(64, 640, 0, 576), 1);     // hinted one pixel to the left
  EXPECT_EQ(letterfit::shift(64, 640, 128, 704), -1);  // and to the right
  EXPECT_EQ(letterfit::shift(64, 640, 33, 609), 0);    // under half a pixel stays
  EXPECT_EQ(letterfit::shift(64, 640, 31, 607), 1);
  EXPECT_EQ(letterfit::shift(64, 640, 64, 704), 0);  // a wider stem moves the center by half as much
}

namespace {

std::vector<uint8_t> readFont(const char* name) {
  std::ifstream file(std::string(FONT_DIR) + "/" + name, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

// Center of the ink in pixels, from the 8-bit coverage the glyph cache receives.
double inkCenter(const freeink::font::GlyphBitmap& glyph) {
  int first = glyph.width;
  int last = -1;
  double firstCover = 0;
  double lastCover = 0;
  for (int x = 0; x < glyph.width; ++x) {
    int peak = 0;
    for (int y = 0; y < glyph.height; ++y) peak = std::max<int>(peak, glyph.pixels[y * glyph.width + x]);
    if (peak == 0) continue;
    if (first > x) first = x, firstCover = peak / 255.0;
    last = x, lastCover = peak / 255.0;
  }
  return glyph.xoff + ((first + 1 - firstCover) + (last + lastCover)) / 2;
}

}  // namespace

class LetterFitFont : public testing::TestWithParam<const char*> {};

// At 15 pt on this panel. Every letter ends within half a pixel of its natural place.
TEST_P(LetterFitFont, KeepsEveryLetterWithinHalfAPixel) {
  const auto bytes = readFont(GetParam());
  ASSERT_FALSE(bytes.empty());
  constexpr uint32_t SIZE = 15 * 150 * 64 / 72;
  FtFont hinted;
  FtFont natural;
  ASSERT_TRUE(hinted.init(bytes.data(), bytes.size(), SIZE / 64));
  ASSERT_TRUE(natural.init(bytes.data(), bytes.size(), SIZE / 64));
  FtFont::RenderOptions options;
  options.hinting = FtFont::HintingMode::None;
  ASSERT_TRUE(natural.setRenderOptions(options));

  double worstBefore = 0;
  double worstAfter = 0;
  int moved = 0;
  for (char32_t c = 'A'; c <= 'z'; ++c) {
    if (c > 'Z' && c < 'a') continue;
    const auto glyph = hinted.glyphId(c);
    FtFont::GlyphMetrics metrics;
    int shift = 0;
    ASSERT_TRUE(letterfit::measure(hinted, glyph, SIZE, metrics, shift));
    EXPECT_GT(metrics.advance26_6, 0);
    EXPECT_LE(std::abs(shift), 1) << static_cast<char>(c);
    const auto* before = hinted.rasterizeGlyph26_6(glyph, SIZE);
    ASSERT_NE(before, nullptr);
    const double hintedCenter = inkCenter(*before);
    // Drawn 16 times larger, whole pixels are fine enough to measure the natural place.
    const auto* large = natural.rasterizeGlyph26_6(glyph, SIZE * 16);
    ASSERT_NE(large, nullptr);
    const double naturalCenter = inkCenter(*large) / 16;
    worstBefore = std::max(worstBefore, std::abs(hintedCenter - naturalCenter));
    worstAfter = std::max(worstAfter, std::abs(hintedCenter + shift - naturalCenter));
    moved += shift != 0;
  }
  RecordProperty("moved", moved);
  std::printf("%s: %d of 52 letters moved, worst %.2f px before, %.2f px after\n", GetParam(), moved, worstBefore,
              worstAfter);
  // Reading the hinted center back from 8-bit coverage is itself inexact on curves.
  EXPECT_LE(worstAfter, 0.55);
  EXPECT_LE(worstAfter, worstBefore);
}

INSTANTIATE_TEST_SUITE_P(Fonts, LetterFitFont,
                         testing::Values("NotoSerif/NotoSerif-Regular.ttf", "NotoSerif/NotoSerif-Bold.ttf",
                                         "NotoSans/NotoSans-Italic.ttf", "OpenDyslexic/OpenDyslexic-Regular.otf"),
                         [](const auto& info) { return "Font" + std::to_string(info.index); });

TEST(LetterFit, LeavesASpaceAlone) {
  const auto bytes = readFont("NotoSerif/NotoSerif-Regular.ttf");
  FtFont font;
  ASSERT_TRUE(font.init(bytes.data(), bytes.size(), 31));
  FtFont::GlyphMetrics metrics;
  int shift = 5;
  ASSERT_TRUE(letterfit::measure(font, font.glyphId(' '), 2000, metrics, shift));
  EXPECT_EQ(shift, 0);
  EXPECT_GT(metrics.advance26_6, 0);
}
