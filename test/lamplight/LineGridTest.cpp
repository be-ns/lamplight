#include <Epub/Page.h>
#include <GfxRenderer.h>
#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "test/ScopedTempDir.h"

#define class struct
#define private public
#include "Epub/parsers/ChapterHtmlSlimParser.h"
#undef private
#undef class

namespace {

constexpr int STEP = 34;
constexpr int BODY_ASCENDER = 24;
constexpr int SMALL_FONT = 67;   // 0.67 of the body size
constexpr int LARGE_FONT = 200;  // twice the body size
constexpr int SMALL_ASCENDER = 16;

// The page of a book in Lamplight's own size: 20 lines of 34 px.
class LineGridTest : public ::testing::Test {
 protected:
  std::string path;
  const ScopedTempDir dir;
  GfxRenderer renderer;
  CssParser css{"/tmp"};
  std::vector<std::unique_ptr<Page>> pages;

  void SetUp() override {
    renderer.fontLineHeights = {{0, 31}, {SMALL_FONT, 21}, {LARGE_FONT, 62}};
    renderer.fontSizePixels = {{0, 31.0f}, {SMALL_FONT, 21.0f}, {LARGE_FONT, 62.0f}};
    renderer.fontAscenders = {{0, BODY_ASCENDER}, {SMALL_FONT, SMALL_ASCENDER}, {LARGE_FONT, 48}};
    renderer.fontMap.emplace(SMALL_FONT, EpdFontFamily(12, nullptr));
    renderer.fontMap.emplace(LARGE_FONT, EpdFontFamily(12, nullptr));
    renderer.setFontVariantProvider(
        {&renderer, [](void*, int, const float scale) { return static_cast<int>(scale * 100 + 0.5f); }});
  }

  void layOut(const std::string& body, const std::string& sheet = "") {
    if (!sheet.empty()) {
      const auto file = dir.path() / "style.css";
      HalFile out;
      ASSERT_TRUE(out.open(file.c_str(), "wb"));
      out.write(sheet.data(), sheet.size());
      out.close();
      HalFile in;
      ASSERT_TRUE(in.open(file.c_str(), "rb"));
      ASSERT_EQ(css.loadFromStream(in), CssParser::ParseResult::Complete);
    }
    path = (dir.path() / "chapter.xhtml").string();
    HalFile file;
    ASSERT_TRUE(file.open(path.c_str(), "wb"));
    const std::string html = "<html><body>" + body + "</body></html>";
    file.write(html.data(), html.size());
    file.close();
    ChapterHtmlSlimParser parser{nullptr, path, renderer, 0,  1.1f, false, 0,  424,     684, false,
                                 false,   {},   true,     "", "",   0,     {}, nullptr, &css};
    parser.publisherFonts = PublisherFonts::All;
    parser.completePageFn = [this](std::unique_ptr<Page> page, uint16_t, uint16_t, uint32_t) {
      pages.push_back(std::move(page));
    };
    ASSERT_TRUE(parser.parseAndBuildPages());
  }

  static std::string words(const int count) {
    std::string text;
    for (int i = 0; i < count; ++i) text += "word ";
    return text;
  }

  struct Line {
    int y;
    int font;
    int page;
  };
  std::vector<Line> lines() const {
    std::vector<Line> found;
    for (size_t i = 0; i < pages.size(); ++i) {
      for (const auto& element : pages[i]->elements) {
        if (element->getTag() != TAG_PageLine) continue;
        const auto& block = *static_cast<const PageLine&>(*element).getBlock();
        found.push_back({element->yPos, block.blockFontId(0), static_cast<int>(i)});
      }
    }
    return found;
  }
  void expectSharedBaselines() const {
    for (const Line& line : lines()) {
      if (line.font == LARGE_FONT) continue;
      const int ascender = line.font == SMALL_FONT ? SMALL_ASCENDER : BODY_ASCENDER;
      EXPECT_EQ((line.y + ascender - BODY_ASCENDER) % STEP, 0) << "page " << line.page << " y " << line.y;
      EXPECT_LE(line.y + (line.font == SMALL_FONT ? 21 : 31), 684);
    }
  }
};

TEST_F(LineGridTest, AFullPageHoldsTwentyLines) {
  layOut("<p>" + words(600) + "</p>");
  ASSERT_GE(pages.size(), 2u);
  EXPECT_EQ(pages[0]->elements.size(), 20u);
  EXPECT_EQ(pages[0]->elements.back()->yPos, 19 * STEP);
}

TEST_F(LineGridTest, SmallHeadingTakesOneWholeLineWithOneEmptyLineBeforeIt) {
  layOut("<p>One line.</p><h2>Heading</h2><p>" + words(300) + "</p>", "h2 { font-size: 0.67em; margin: 1.3em 0 0 0; }");
  const auto all = lines();
  ASSERT_GE(all.size(), 3u);
  EXPECT_EQ(all[0].y, 0);
  EXPECT_EQ(all[1].font, SMALL_FONT);
  EXPECT_EQ(all[1].y, 2 * STEP + BODY_ASCENDER - SMALL_ASCENDER);
  EXPECT_EQ(all[2].y, 3 * STEP);
  expectSharedBaselines();
}

TEST_F(LineGridTest, TextReturnsToTheGridAfterLargeTypeRulesAndMargins) {
  std::string body = "<h1>Title</h1>";
  for (int i = 0; i < 12; ++i) {
    body += "<p style=\"margin: 7px 0 3px 0\">" + words(20 + i) + "</p><hr/>";
    if (i % 4 == 3) body += "<h1>Part</h1><h2>Section</h2>";
  }
  layOut(body, "h1 { font-size: 2em; margin: 11px 0; } h2 { font-size: 0.67em; margin: 13px 0 0 0; }");
  ASSERT_GE(pages.size(), 2u);
  expectSharedBaselines();
}

TEST_F(LineGridTest, HeadingCarriedToTheNextPageStartsOnItsFirstLine) {
  // 18 lines, one empty, then the heading on the last line: it moves with its paragraph.
  std::string body;
  for (int i = 0; i < 18; ++i) body += "<p>Line.</p>";
  layOut(body + "<h2>Heading</h2><p>" + words(100) + "</p>", "h2 { font-size: 0.67em; margin: 1.3em 0 0 0; }");
  ASSERT_GE(pages.size(), 2u);
  const auto all = lines();
  EXPECT_EQ(all[17].page, 0);
  EXPECT_EQ(all[18].page, 1);
  EXPECT_EQ(all[18].font, SMALL_FONT);
  EXPECT_EQ(all[18].y, BODY_ASCENDER - SMALL_ASCENDER);
  EXPECT_EQ(all[19].y, STEP);
  expectSharedBaselines();
}

TEST_F(LineGridTest, TightParagraphMarginsDoNotOpenEmptyLines) {
  layOut("<p style=\"margin: 0 0 6px 0\">One.</p><p style=\"margin: 0 0 6px 0\">Two.</p><p>Three.</p>");
  const auto all = lines();
  ASSERT_EQ(all.size(), 3u);
  EXPECT_EQ(all[1].y, STEP);
  EXPECT_EQ(all[2].y, 2 * STEP);
}

TEST_F(LineGridTest, TextNeverMovesUpIntoARule) {
  layOut("<p>One.</p><hr/><p>Two.</p>");
  int ruleY = -1;
  for (const auto& element : pages.at(0)->elements) {
    if (element->getTag() == TAG_PageHorizontalRule) ruleY = element->yPos;
  }
  const auto all = lines();
  ASSERT_EQ(all.size(), 2u);
  ASSERT_GT(ruleY, 0);
  EXPECT_GT(all[1].y, ruleY);
  EXPECT_EQ(all[1].y % STEP, 0);
}

TEST_F(LineGridTest, BoxedTextKeepsItsFrameClearOfTheLineAbove) {
  layOut("<p>One.</p><div style=\"border: 2px solid black; padding: 5px\"><p>Two.</p></div><p>Three.</p>");
  const auto all = lines();
  ASSERT_EQ(all.size(), 3u);
  for (const auto& element : pages.at(0)->elements) {
    if (element->getTag() == TAG_PageBorderBox) {
      EXPECT_GE(element->yPos, STEP);
    }
  }
  expectSharedBaselines();
}

TEST_F(LineGridTest, DropCapUsesTheFontOfItsOwnRule) {
  renderer.embeddedFamilies = {};
  const std::string sheet =
      "@font-face { font-family: Display; src: url(d.ttf); } p.first::first-letter { initial-letter: 3; "
      "font-family: Display; }";
  layOut("<p class=\"first\">" + words(200) + "</p>", sheet);
  renderer.embeddedFamilies = {css.resolveStyle("p", "first", "", nullptr, 0, CssPseudo::FirstLetter).fontFamily};
  ASSERT_NE(renderer.embeddedFamilies[0], 0u);
  pages.clear();
  layOut("<p class=\"first\">" + words(200) + "</p>");
  const auto& first = *pages.at(0)->elements.at(0);
  ASSERT_EQ(first.getTag(), TAG_PageDropCap);
  // The stored form is the position, then the font id.
  const auto file = dir.path() / "cap.bin";
  HalFile out;
  ASSERT_TRUE(out.open(file.c_str(), "wb"));
  ASSERT_TRUE(pages[0]->elements[0]->serialize(out));
  out.close();
  int32_t stored[2] = {};
  HalFile in;
  ASSERT_TRUE(in.open(file.c_str(), "rb"));
  in.read(stored, sizeof(stored));
  EXPECT_EQ(stored[1], 900300);
  expectSharedBaselines();
}

// Safe mode sets the page the way CrossPoint does.
TEST_F(LineGridTest, SafeModeLeavesTheGrid) {
  lamplight::layoutOn = false;
  layOut("<p>One.</p><h2>Heading</h2><p>Two.</p>", "h2 { font-size: 0.67em; margin: 1.3em 0 0 0; }");
  lamplight::layoutOn = true;
  const auto all = lines();
  ASSERT_EQ(all.size(), 3u);
  EXPECT_EQ(all[2].y, all[1].y + 23);
}

}  // namespace
