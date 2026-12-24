#include <Epub.h>
#include <Epub/Page.h>
#include <GfxRenderer.h>
#include <gtest/gtest.h>

#include <memory>
#include <set>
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
constexpr int BODY_ASCENDER = 32;
constexpr int BODY_HEIGHT = 43;  // of the font itself: its lowest letters reach into the next line
constexpr int SMALL_FONT = 67;   // 0.67 of the body size
constexpr int LARGE_FONT = 200;  // twice the body size
constexpr int SMALL_ASCENDER = 21;
constexpr int SMALL_HEIGHT = 29;
constexpr int VIEWPORT_HEIGHT = 19 * STEP + BODY_HEIGHT;

// The page of a book in Lamplight's own size: 20 lines of 34 px.
class LineGridTest : public ::testing::Test {
 protected:
  std::string path;
  const ScopedTempDir dir;
  GfxRenderer renderer;
  CssParser css{"/tmp"};
  std::vector<std::unique_ptr<Page>> pages;
  std::shared_ptr<Epub> epub;

  void SetUp() override {
    renderer.fontLineHeights = {{0, BODY_HEIGHT}, {SMALL_FONT, SMALL_HEIGHT}, {LARGE_FONT, 85}};
    renderer.fontSizePixels = {{0, 31.0f}, {SMALL_FONT, 21.0f}, {LARGE_FONT, 62.0f}};
    renderer.fontAscenders = {{0, BODY_ASCENDER}, {SMALL_FONT, SMALL_ASCENDER}, {LARGE_FONT, 64}};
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
    ChapterHtmlSlimParser parser{epub, path, renderer, 0,  1.1f, false, 0,       424, VIEWPORT_HEIGHT, false, false,
                                 {},   true, "",       "", 0,    {},    nullptr, &css};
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
      EXPECT_LE(line.y + (line.font == SMALL_FONT ? SMALL_HEIGHT : BODY_HEIGHT), VIEWPORT_HEIGHT);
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

// Wherever the page ends, a large heading and the first lines after it land on the grid of the page they are on.
TEST_F(LineGridTest, LargeHeadingsMoveWithTheirParagraphOntoTheGrid) {
  int carried = 0;
  for (const char* margin : {"0", "9px 0", "20px 0 0 0", "0 0 15px 0"}) {
    for (int above = 8; above <= 19; ++above) {
      for (const int wordCount : {5, 12, 20, 60}) {
        pages.clear();
        std::string body;
        for (int i = 0; i < above; ++i) body += "<p>Line.</p>";
        layOut(body + "<h1>Heading</h1><p>" + words(wordCount) + "</p>" + body,
               std::string("h1 { font-size: 2em; margin: ") + margin + "; }");
        SCOPED_TRACE(std::string(margin) + ", " + std::to_string(above) + " lines above, " + std::to_string(wordCount) +
                     " words");
        expectSharedBaselines();
        const auto all = lines();
        for (size_t i = 1; i < all.size(); ++i) {
          if (all[i].page != all[i - 1].page) continue;
          EXPECT_GE(all[i].y - all[i - 1].y, all[i - 1].font == LARGE_FONT ? 62 : STEP);
        }
        carried += all[above].page == 1 && all[above].font == LARGE_FONT;
      }
    }
  }
  EXPECT_GT(carried, 10);
}

TEST_F(LineGridTest, LinksMoveWithTheirLine) {
  std::string body;
  for (int i = 0; i < 17; ++i) body += "<p>Line.</p>";
  layOut(body + "<h1>Heading</h1><p><a href='#one'>one</a> " + words(100) + "</p>",
         "h1 { font-size: 2em; margin: 9px 0; }");
  ASSERT_GE(pages.size(), 2u);
  ASSERT_EQ(pages[1]->links.size(), 1u);
  const auto all = lines();
  ASSERT_EQ(all[17].font, LARGE_FONT);
  ASSERT_EQ(all[17].page, 1);
  EXPECT_EQ(pages[1]->links[0].y, all[18].y);
  EXPECT_EQ(all[18].y % STEP, 0);
}

TEST_F(LineGridTest, TextReturnsToTheGridAfterALargerWord) {
  layOut("<p>" + words(30) + "<span class='big'>word</span> " + words(200) + "</p>", ".big { font-size: 2em; }");
  const auto all = lines();
  size_t large = 0;
  while (all[large].y % STEP == 0 && all[large + 1].y - all[large].y == STEP) ++large;
  ASSERT_LT(large + 2, all.size());
  for (size_t i = large + 1; i < all.size(); ++i) EXPECT_EQ(all[i].y % STEP, 0) << "line " << i;
  EXPECT_LE(all[large + 1].y - all[large].y, 2 * STEP);
}

// A paragraph wholly in larger words keeps an even step instead of skipping lines.
TEST_F(LineGridTest, ParagraphsInLargerWordsStayEven) {
  renderer.fontLineHeights[130] = 40;
  renderer.fontAscenders[130] = BODY_ASCENDER + 7;
  renderer.fontMap.emplace(130, EpdFontFamily(12, nullptr));
  layOut("<p><span class='big'>" + words(60) + "</span></p>", ".big { font-size: 1.3em; }");
  const auto all = lines();
  ASSERT_GT(all.size(), 5u);
  for (size_t i = 1; i < all.size() && all[i].page == 0; ++i) EXPECT_EQ(all[i].y - all[i - 1].y, 44);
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
// Columns are planned with the same space between words that the text is set with.
TEST_F(LineGridTest, TableRowsThatFitStayOnOneLine) {
  renderer.spaceAdvance = 5;
  renderer.glyphAdvance = [](const uint32_t cp) { return cp == ' ' ? 5 : 10; };
  int checked = 0;
  for (int letters = 10; letters <= 30; ++letters) {
    pages.clear();
    layOut("<table><tr><td>a bb a bb " + std::string(letters, 'c') + "</td><td>a bb a b</td></tr></table>");
    std::set<int> rows;
    for (const Line& line : lines()) rows.insert(line.y);
    const int natural = (letters + 6) * 10 + 4 * 7 + 5 * 10 + 3 * 7 + 4 * 4;  // letters, spaces and padding
    if (natural > 424) continue;
    EXPECT_EQ(rows.size(), 1u) << letters << " letters, " << natural << " px";
    ++checked;
  }
  EXPECT_GT(checked, 12);
}

TEST_F(LineGridTest, TheBooksOwnIndentCounts) {
  layOut("<p class='none'>" + words(20) + "</p><p class='wide'>" + words(20) + "</p><p>" + words(20) + "</p>",
         ".none { text-indent: 0; } .wide { text-indent: 1.5em; }");
  std::vector<int> starts;
  for (const auto& page : pages) {
    for (const auto& element : page->elements) {
      const auto& block = *static_cast<const PageLine&>(*element).getBlock();
      if (block.wordXpos(0) > 0 || starts.empty()) starts.push_back(block.wordXpos(0));
    }
  }
  // None, one and a half em, and the reader's own setting for a paragraph that doesn't say.
  EXPECT_EQ(starts, (std::vector<int>{0, BODY_ASCENDER * 3 / 2, 14}));
}

TEST_F(LineGridTest, LinesThatTheBookCentersStayCentered) {
  layOut("<div class='open'><p>word</p></div><p class='right'>word</p><p class='left'>" + words(30) + "</p>",
         ".open { text-align: center; } .right { text-align: right; } .left { text-align: left; }");
  std::vector<const TextBlock*> blocks;
  for (const auto& element : pages[0]->elements) {
    blocks.push_back(static_cast<const PageLine&>(*element).getBlock());
  }
  EXPECT_EQ(blocks[0]->wordXpos(0), (424 - 32) / 2);
  EXPECT_EQ(blocks[1]->wordXpos(0), 424 - 32);
  EXPECT_EQ(blocks[2]->getBlockStyle().alignment, CssTextAlign::Justify) << "running text follows the setting";
}

// A picture of 300 px and what stands above and below it.
struct Placed {
  size_t page;
  int y;
};
class CaptionTest : public LineGridTest {
 protected:
  Placed picture{99, 0};
  std::vector<Placed> caption;

  void layOutFigure(const int linesAbove, const int captionWords, const char* figure = "figcaption") {
    epub = std::make_shared<Epub>();
    epub->imageBytes = {'G', 'I', 'F', '8', '9', 'a', 100, 0, 44, 1};
    Epub::enableGifProbeForTest = true;
    pages.clear();
    caption.clear();
    std::string above;
    for (int i = 0; i < linesAbove; ++i) above += "<p>above</p>";
    std::string below;
    for (int i = 0; i < captionWords; ++i) below += "caption ";
    layOut(above + "<figure><img src='a.gif'/><" + figure + " class='caption'>" + below + "</" + figure +
           "></figure><p>after</p>");
    Epub::enableGifProbeForTest = false;
    for (size_t page = 0; page < pages.size(); ++page) {
      for (const auto& element : pages[page]->elements) {
        if (element->getTag() == TAG_PageImage) picture = {page, element->yPos};
        if (element->getTag() != TAG_PageLine) continue;
        const auto& block = *static_cast<const PageLine&>(*element).getBlock();
        if (std::string(block.wordText(0)) == "caption") caption.push_back({page, element->yPos});
      }
    }
  }
};

TEST_F(CaptionTest, PictureAndCaptionShareAPage) {
  for (const char* tag : {"figcaption", "p"}) {
    for (int above = 0; above <= 20; ++above) {
      for (const int captionWords : {3, 12, 20, 40}) {
        layOutFigure(above, captionWords, tag);
        ASSERT_FALSE(caption.empty());
        EXPECT_EQ(caption[0].page, picture.page) << tag << " " << above << " lines above, " << captionWords << " words";
        EXPECT_GE(caption[0].y, picture.y + 300) << above;
        for (const Placed& line : caption) EXPECT_EQ(line.y % STEP, 0) << above;
        size_t all = 0;
        for (const Line& line : lines()) all += line.y >= 0;
        EXPECT_EQ(all, above + caption.size() + 1) << "every line is there once";
      }
    }
  }
}

TEST_F(CaptionTest, PlainTextLeavesThePictureWhereItIs) {
  epub = std::make_shared<Epub>();
  epub->imageBytes = {'G', 'I', 'F', '8', '9', 'a', 100, 0, 44, 1};
  Epub::enableGifProbeForTest = true;
  std::string above;
  for (int i = 0; i < 11; ++i) above += "<p>above</p>";
  layOut(above + "<div><img src='a.gif'/></div><p>after</p>");
  Epub::enableGifProbeForTest = false;
  ASSERT_EQ(pages.size(), 2u);
  EXPECT_EQ(pages[0]->elements.back()->getTag(), TAG_PageImage);
}

TEST_F(LineGridTest, SafeModeLeavesTheGrid) {
  lamplight::layoutOn = false;
  layOut("<p>One.</p><h2>Heading</h2><p>Two.</p>", "h2 { font-size: 0.67em; margin: 1.3em 0 0 0; }");
  lamplight::layoutOn = true;
  const auto all = lines();
  ASSERT_EQ(all.size(), 3u);
  EXPECT_EQ(all[2].y, all[1].y + 23);
}

}  // namespace
