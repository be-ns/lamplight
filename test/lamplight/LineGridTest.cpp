#include <Epub.h>
#include <GfxRenderer.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "test/ScopedTempDir.h"

#define class struct
#define private public
#include "Epub/Page.h"
#include "Epub/parsers/AnchorTextOffset.h"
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
  std::vector<uint32_t> pageStarts;
  std::map<std::string, int> anchors;
  std::shared_ptr<Epub> epub;

  void SetUp() override {
    renderer.fontLineHeights = {{0, BODY_HEIGHT}, {SMALL_FONT, SMALL_HEIGHT}, {LARGE_FONT, 85}};
    renderer.fontSizePixels = {{0, 31.0f}, {SMALL_FONT, 21.0f}, {LARGE_FONT, 62.0f}};
    renderer.fontAscenders = {{0, BODY_ASCENDER}, {SMALL_FONT, SMALL_ASCENDER}, {LARGE_FONT, 64}};
    renderer.glyphTops = {{0, 23}, {SMALL_FONT, 15}, {LARGE_FONT, 46}};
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
    parser.completePageFn = [this](std::unique_ptr<Page> page, uint16_t, uint16_t, const uint32_t start) {
      pages.push_back(std::move(page));
      pageStarts.push_back(start);
    };
    ASSERT_TRUE(parser.parseAndBuildPages());
    anchors.clear();
    for (const auto& [id, page] : parser.getAnchors()) anchors[id] = page;
  }

  // A font of `percent` of the body size.
  void addFont(const int percent) {
    renderer.fontLineHeights[percent] = BODY_HEIGHT * percent / 100;
    renderer.fontSizePixels[percent] = 0.31f * percent;
    renderer.fontAscenders[percent] = BODY_ASCENDER * percent / 100;
    renderer.glyphTops[percent] = 23 * percent / 100;
    renderer.fontMap.emplace(percent, EpdFontFamily(12, nullptr));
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

// Slightly larger words stay in the even flow of their paragraph, which is back on the grid a few lines later.
TEST_F(LineGridTest, SlightlyLargerWordsLeaveNoGap) {
  for (const int percent : {110, 120, 130, 150}) {
    addFont(percent);
    pages.clear();
    layOut("<p>" + words(30) + "<span class='big'>word</span> " + words(300) + "</p>",
           ".big { font-size: " + std::to_string(percent / 100.0) + "em; }");
    const auto all = lines();
    int offGrid = 0;
    for (size_t i = 1; i < all.size(); ++i) {
      SCOPED_TRACE(std::to_string(percent) + "%, line " + std::to_string(i));
      if (all[i].page != all[i - 1].page) continue;
      // yPos is the top of the larger word's font, baselines are what is even.
      const auto baseline = [&](const size_t line) {
        const auto& block = *static_cast<const PageLine&>(*pages[all[line].page]->elements[line % 20]).getBlock();
        return all[line].y + block.lineAscent(renderer, 0);
      };
      if (all[i].page == 0) {
        EXPECT_GE(baseline(i) - baseline(i - 1), STEP - 2);
        EXPECT_LE(baseline(i) - baseline(i - 1), STEP + 23 * (percent - 100) / 100);
      }
      offGrid += (baseline(i) - BODY_ASCENDER) % STEP != 0;
    }
    EXPECT_LE(offGrid, 7) << percent;
    EXPECT_EQ(all.back().y % STEP, 0);
  }
}

TEST_F(LineGridTest, DropCapAfterACarriedHeadingIsOnTheGrid) {
  addFont(150);
  for (const char* heading : {"0.67em; margin: 0.4em 0", "1.5em; margin: 0.42em 0"}) {
    int carried = 0;
    for (int above = 12; above <= 19; ++above) {
      SCOPED_TRACE(std::string(heading) + ", lines above: " + std::to_string(above));
      pages.clear();
      std::string body;
      for (int i = 0; i < above; ++i) body += "<p>Line.</p>";
      layOut(body + "<h2>Heading</h2><p class='cap'>" + words(150) + "</p>",
             "h2 { font-size: " + std::string(heading) + "; } p.cap::first-letter { initial-letter: 3; }");
      size_t caps = 0;
      for (const auto& page : pages) {
        for (const auto& element : page->elements) {
          if (element->getTag() == TAG_PageDropCap) {
            ++caps;
            EXPECT_EQ((element->yPos - BODY_ASCENDER) % STEP, 0) << "its baseline";
            carried += page != pages[0] && page->elements[0]->getTag() == TAG_PageLine;
          } else if (element->getTag() == TAG_PageLine) {
            const auto& block = *static_cast<const PageLine&>(*element).getBlock();
            if (block.blockFontId(0) == 0) {
              EXPECT_EQ(element->yPos % STEP, 0);
            }
          }
        }
      }
      EXPECT_EQ(caps, 1u);
    }
    EXPECT_GT(carried, 0) << heading;
  }
}

// Headings that come along can leave too little room for the letter.
TEST_F(LineGridTest, DropCapStaysOnThePageBelowTallHeadings) {
  addFont(150);
  int headingsLaidOut = 0;
  for (int above = 0; above <= 20; ++above) {
    SCOPED_TRACE(above);
    pages.clear();
    std::string lines;
    for (int i = 0; i < above; ++i) lines += "<p>Line.</p>";
    layOut(lines + "<h2>One</h2><h2>Two</h2><p class='cap'>" + words(150) + "</p>",
           "h2 { font-size: 1.5em; margin: 0; } p.cap::first-letter { initial-letter: 3; }");
    for (const auto& page : pages) {
      int cap = -1;
      for (const auto& element : page->elements) {
        if (element->getTag() == TAG_PageDropCap) {
          cap = element->yPos;
          EXPECT_LE(cap, VIEWPORT_HEIGHT - BODY_HEIGHT + BODY_ASCENDER);
          EXPECT_EQ((cap - BODY_ASCENDER) % STEP, 0);
        } else if (cap >= 0 && element->getTag() == TAG_PageLine) {
          EXPECT_EQ(element->yPos, cap - BODY_ASCENDER - 2 * STEP) << "the first line beside it";
          break;
        }
      }
      if (cap >= 0) {
        EXPECT_GE(page->elements.size(), 4u) << "lines beside it";
      }
      // Counts the headings this sweep lays out, so the check below cannot pass without seeing any.
      for (const auto& element : page->elements) {
        if (element->getTag() != TAG_PageLine) continue;
        const std::string word = static_cast<const PageLine&>(*element).getBlock()->wordText(0);
        if (word == "One" || word == "ONE" || word == "Two" || word == "TWO") ++headingsLaidOut;
      }
      // No page ends with a heading (quality suite 5, pass 4).
      if (!page->elements.empty() && page->elements.back()->getTag() == TAG_PageLine) {
        const auto& block = *static_cast<const PageLine&>(*page->elements.back()).getBlock();
        const std::string last = block.wordText(0);
        EXPECT_TRUE(last != "One" && last != "ONE" && last != "Two" && last != "TWO") << "a heading ends the page";
      }
    }
  }
  EXPECT_GT(headingsLaidOut, 0) << "the sweep lays out no heading";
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

// Books in Hebrew and Arabic often set their running text to the right, where it starts anyway.
TEST_F(LineGridTest, RightToLeftTextFollowsTheSetting) {
  const std::string word = "\u05e9\u05dc\u05d5\u05dd ";
  std::string text;
  for (int i = 0; i < 40; ++i) text += word;
  layOut("<div class='book'><p class='right'>" + text + "</p><p class='left'>" + word + "</p></div>",
         ".book { direction: rtl; } .right { text-align: right; } .left { text-align: left; }");
  const auto& elements = pages[0]->elements;
  EXPECT_EQ(static_cast<const PageLine&>(*elements.front()).getBlock()->getBlockStyle().alignment,
            CssTextAlign::Justify);
  EXPECT_EQ(static_cast<const PageLine&>(*elements.back()).getBlock()->getBlockStyle().alignment, CssTextAlign::Left);
}

// A picture of 300 px and what stands above and below it.
struct Placed {
  size_t page;
  int y;
};
class CaptionTest : public LineGridTest {
 protected:
  Placed picture{99, 0};
  Placed heading{99, 0};
  std::vector<Placed> caption;

  void layOutFigure(const int linesAbove, const int captionWords, const char* figure = "figcaption",
                    const std::string& sheet = "", const std::string& before = "") {
    epub = std::make_shared<Epub>();
    epub->imageBytes = {'G', 'I', 'F', '8', '9', 'a', 100, 0, 44, 1};
    Epub::enableGifProbeForTest = true;
    pages.clear();
    caption.clear();
    heading = {99, 0};
    std::string above;
    for (int i = 0; i < linesAbove; ++i) above += "<p>above</p>";
    std::string below;
    for (int i = 0; i < captionWords; ++i) below += "caption ";
    layOut(above + before + "<figure id='fig'><img src='a.gif'/><" + figure + " class='caption'>" + below + "</" +
               figure + "></figure><p>after</p>",
           sheet);
    Epub::enableGifProbeForTest = false;
    for (size_t page = 0; page < pages.size(); ++page) {
      for (const auto& element : pages[page]->elements) {
        if (element->getTag() == TAG_PageImage) picture = {page, element->yPos};
        if (element->getTag() != TAG_PageLine) continue;
        const auto& block = *static_cast<const PageLine&>(*element).getBlock();
        if (std::string(block.wordText(0)) == "caption") caption.push_back({page, element->yPos});
        // A section heading is uppercase on the page: the stylesheet sets text-transform.
        const std::string word = block.wordText(0);
        if (word == "heading" || word == "HEADING") heading = {page, element->yPos};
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

// Each frame has something in it, and only a frame that goes on from an earlier page has no top edge.
TEST_F(CaptionTest, FramesMoveWithTheirPicture) {
  const std::string frame = "figure { border: 2px solid black; padding: 8px; }";
  for (int above = 0; above <= 20; ++above) {
    for (const int captionWords : {3, 12, 20, 40}) {
      SCOPED_TRACE(std::to_string(above) + " lines above, " + std::to_string(captionWords) + " words");
      layOutFigure(above, captionWords, "figcaption", frame);
      ASSERT_FALSE(caption.empty());
      EXPECT_EQ(caption[0].page, picture.page);
      bool opened = false;
      for (const auto& page : pages) {
        for (const auto& element : page->elements) {
          if (element->getTag() != TAG_PageBorderBox) continue;
          const auto& box = static_cast<const PageBorderBox&>(*element);
          int inside = 0;
          for (const auto& other : page->elements) {
            const auto tag = other->getTag();
            if (tag != TAG_PageLine && tag != TAG_PageImage) continue;
            inside += other->yPos >= box.yPos && other->yPos < box.yPos + box.height;
          }
          EXPECT_GT(inside, 0) << "an empty frame";
          EXPECT_EQ(box.sides[0].visible(), !opened);
          opened = true;
        }
      }
      EXPECT_TRUE(opened);
    }
  }
}

TEST_F(CaptionTest, AHeadingStaysWithItsPicture) {
  int together = 0;
  for (int above = 0; above <= 20; ++above) {
    for (const int captionWords : {3, 12, 20, 40}) {
      SCOPED_TRACE(std::to_string(above) + " lines above, " + std::to_string(captionWords) + " words");
      layOutFigure(above, captionWords, "figcaption", "", "<h2>heading</h2>");
      ASSERT_FALSE(caption.empty());
      EXPECT_EQ(heading.page, picture.page);
      EXPECT_LT(heading.y, picture.y);
      EXPECT_EQ(caption[0].page, picture.page);
      EXPECT_GE(caption[0].y, picture.y + 300);
      together += picture.page == 1;
      size_t all = 0;
      for (const Line& line : lines()) all += line.y >= 0;
      EXPECT_EQ(all, above + caption.size() + 2) << "every line is there once";
    }
  }
  EXPECT_GT(together, 0);
}

// The frame stands between the lines of the heading and the picture, and does not move.
TEST_F(CaptionTest, AHeadingInAFrameKeepsItsPicture) {
  int apart = 0;
  for (int above = 0; above <= 20; ++above) {
    for (const int captionWords : {3, 12, 20, 40}) {
      SCOPED_TRACE(std::to_string(above) + " lines above, " + std::to_string(captionWords) + " words");
      layOutFigure(above, captionWords, "figcaption", "h2 { background-color: #cccccc; padding: 6px; }",
                   "<h2>heading</h2>");
      ASSERT_FALSE(caption.empty());
      size_t all = 0;
      for (const Line& line : lines()) all += line.y >= 0;
      EXPECT_EQ(all, above + caption.size() + 2) << "every line is there once";
      apart += caption[0].page != picture.page;
      if (heading.page == picture.page) continue;
      EXPECT_GT(heading.y + 43 + 6 + 300, VIEWPORT_HEIGHT - 2 * STEP) << "there was no room below the heading";
    }
  }
  EXPECT_GT(apart, 0);
}

TEST_F(CaptionTest, LinksLeadToThePageOfTheFigure) {
  for (const char* above : {"", "<h2 id='head'>heading</h2>"}) {
    for (int lines = 0; lines <= 20; ++lines) {
      layOutFigure(lines, 20, "figcaption", "", above);
      EXPECT_EQ(anchors.at("fig"), static_cast<int>(picture.page)) << lines << " lines above";
      if (*above) {
        EXPECT_EQ(anchors.at("head"), static_cast<int>(heading.page)) << lines << " lines above";
      }
    }
  }
}

TEST_F(LineGridTest, LinksLeadToThePageOfTheTextTheyMark) {
  for (int above = 14; above <= 21; ++above) {
    pages.clear();
    std::string body;
    for (int i = 0; i < above; ++i) body += "<p>Line.</p>";
    layOut(body + "<h2 id='head'>Heading</h2><p id='text'>" + words(100) + "</p><p id='last'>end</p>",
           "h2 { font-size: 0.67em; margin: 1.3em 0 0 0; }");
    const auto all = lines();
    EXPECT_EQ(anchors.at("head"), all[above].page) << above;
    EXPECT_EQ(anchors.at("text"), all[above + 1].page) << above;
    EXPECT_EQ(anchors.at("last"), all.back().page) << above;
  }
}

// Every word of the pages, with its place; drop caps in brackets.
std::string contentOf(const std::vector<std::unique_ptr<Page>>& pages) {
  std::string all;
  for (const auto& page : pages) {
    for (const auto& element : page->elements) {
      all += std::to_string(element->yPos) + ": ";
      if (element->getTag() == TAG_PageDropCap)
        all += "[" + std::string(static_cast<const PageDropCap&>(*element).getText()) + "] ";
      if (element->getTag() != TAG_PageLine) continue;
      const auto& block = *static_cast<const PageLine&>(*element).getBlock();
      for (uint16_t i = 0; i < block.wordCount(); ++i) {
        all += std::to_string(block.wordXpos(i)) + " " + block.wordText(i) + " ";
      }
    }
    all += "\n";
  }
  return all;
}

TEST_F(LineGridTest, InvisibleCharactersLeaveNoTrace) {
  const std::string sheet = "p.cap::first-letter { font-size: 3em; float: left; }";
  const auto chapter = [](const std::string& mark) {
    return "<p class='cap'>" + mark + "Once " + mark + "<i>" + mark + "</i>upon—a time" + mark + " there <b>was" +
           mark + "</b>— a " + words(40) + "</p><ul><li>" + mark + "<p>item</p></li></ul><p>" + mark +
           "</p><p>The <span>" + mark + "</span> end.</p>";
  };
  layOut(chapter(""), sheet);
  const std::string plain = contentOf(pages);
  EXPECT_NE(plain.find("[O]"), std::string::npos) << plain;
  for (const char* mark : {"&#x200C;", "&#x200E;", "&#x202A;", "&#x202C;", "&#x2068;", "&#xFE0E;"}) {
    pages.clear();
    layOut(chapter(mark), sheet);
    EXPECT_EQ(contentOf(pages), plain) << mark;
  }
}

TEST_F(LineGridTest, LinksToInvisibleCharactersLeadToTheTextAfterThem) {
  for (const char* marks : {"&#xFEFF;", "&#x2060;", "&#x200B;&#x200E;", "&#xFE0E;"}) {
    pages.clear();
    pageStarts.clear();
    layOut("<p>Before</p><p style='page-break-before:always'><span id='note'>" + std::string(marks) +
           "Note</span></p>");
    ASSERT_EQ(pageStarts.size(), 2u);
    const auto offset = findAnchorTextOffset(path, "note");
    ASSERT_TRUE(offset.has_value());
    EXPECT_EQ(*offset, pageStarts[1]) << marks;
  }
}

// Tables are measured from the file, and ruby readings are not words of the text.
TEST_F(LineGridTest, InvisibleCharactersTakeNoWidthInTablesAndReadings) {
  renderer.glyphAdvance = [](const uint32_t cp) { return lamplight::drawsNothing(cp) ? 0 : cp == ' ' ? 5 : 10; };
  const auto places = [this](const std::string& body) {
    pages.clear();
    layOut(body);
    std::vector<std::pair<int, int>> found;
    for (const auto& page : pages) {
      for (const auto& element : page->elements) {
        if (element->getTag() != TAG_PageLine) continue;
        const auto& block = *static_cast<const PageLine&>(*element).getBlock();
        for (uint16_t i = 0; i < block.wordCount(); ++i) {
          found.emplace_back(element->xPos + block.wordXpos(i), element->yPos);
        }
      }
    }
    return found;
  };
  const auto table = [&](const std::string& mark) {
    const std::string name = std::string(38, 'a') + mark + "aa";
    return places("<table><tr><td>" + name + "</td><td>one two three four five six</td></tr></table>");
  };
  const auto ruby = [&](const std::string& mark) {
    return places("<p>so<ruby>漢<rt>" + mark + "かんじか" + mark + "</rt></ruby>so</p>");
  };
  const auto plainTable = table("");
  const auto plainRuby = ruby("");
  ASSERT_GE(plainTable.size(), 7u);
  ASSERT_EQ(plainRuby.size(), 3u);
  for (const char* mark : {"\u200D", "\u200E", "\u2066", "\uFE0E"}) {
    EXPECT_EQ(table(mark), plainTable);
    EXPECT_EQ(ruby(mark), plainRuby);
  }
}

TEST_F(LineGridTest, ANarrowNoBreakSpaceStandsAlone) {
  layOut("<p>10&#x202F;000</p>");
  const auto& block = *static_cast<const PageLine&>(*pages[0]->elements[0]).getBlock();
  ASSERT_EQ(block.wordCount(), 3);
  EXPECT_STREQ(block.wordText(1), "\u202F");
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

// A paragraph with a drop cap of three lines, with filler lines and other blocks above it.
class DropCapPagesTest : public LineGridTest {
 protected:
  static constexpr const char* SHEET =
      "p.cap::first-letter { initial-letter: 3; } h2 { font-size: 0.67em; margin: 1.3em 0 0 0; } "
      ".big { font-size: 2em; }";
  static constexpr int PAGE_LINES = 20;
  static constexpr int CAP_LINES = 3;

  struct Placed {
    int page;
    int y;
  };
  Placed cap{-1, 0};
  Placed heading{-1, 0};
  Placed picture{-1, 0};
  std::vector<Placed> text;  // the lines of the paragraph
  size_t caps = 0;
  size_t fillerLines = 0;

  static std::string filler(const int count) {
    std::string body;
    for (int i = 0; i < count; ++i) body += "<p>Line.</p>";
    return body;
  }
  static std::string capParagraph(const int wordCount, const std::string& inside = "") {
    std::string body = "<p class='cap'>";
    for (int i = 0; i < wordCount; ++i) body += i == 6 ? inside + "drop " : "drop ";
    return body + "</p>";
  }

  void layOutAndFind(const std::string& body) {
    pages.clear();
    layOut(body, SHEET);
    cap = heading = picture = {-1, 0};
    text.clear();
    caps = fillerLines = 0;
    for (size_t page = 0; page < pages.size(); ++page) {
      for (const auto& element : pages[page]->elements) {
        const Placed here{static_cast<int>(page), element->yPos};
        if (element->getTag() == TAG_PageDropCap) {
          cap = here;
          ++caps;
        } else if (element->getTag() == TAG_PageImage) {
          picture = here;
        }
        if (element->getTag() != TAG_PageLine) continue;
        const std::string word = static_cast<const PageLine&>(*element).getBlock()->wordText(0);
        if (word == "rop" || word == "drop") text.push_back(here);
        if (word == "Heading" || word == "HEADING") heading = here;
        fillerLines += word == "Line.";
      }
    }
  }

  size_t linesOnPage(const int page) const {
    return static_cast<size_t>(
        std::count_if(text.begin(), text.end(), [page](const Placed& line) { return line.page == page; }));
  }

  // The rules of Q09, whatever stands above the paragraph.
  void expectTheRules() const {
    ASSERT_EQ(caps, 1u);
    ASSERT_FALSE(text.empty());
    EXPECT_EQ((cap.y - BODY_ASCENDER) % STEP, 0) << "the letter's baseline";
    // The letter and the lines beside it.
    for (size_t i = 0; i < std::min<size_t>(CAP_LINES, text.size()); ++i) {
      EXPECT_EQ(text[i].page, cap.page) << "line " << i << " left its letter";
    }
    const int capTop = cap.y - BODY_ASCENDER - (CAP_LINES - 1) * STEP;
    EXPECT_LE(capTop + CAP_LINES * STEP, PAGE_LINES * STEP) << "the letter reaches below the page";
    for (size_t i = 0; i < text.size(); ++i) {
      if (text[i].page == cap.page) {
        EXPECT_GE(text[i].y, capTop + static_cast<int>(i) * STEP) << "line " << i;
      }
    }
    // No line alone on either page.
    if (text.size() >= 2 && text.front().page != text.back().page) {
      EXPECT_GE(linesOnPage(text.front().page), 2u) << "the first line is alone";
      EXPECT_GE(linesOnPage(text.back().page), 2u) << "the last line is alone";
    }
    for (size_t i = 1; i < text.size(); ++i) {
      EXPECT_TRUE(text[i].page == text[i - 1].page ? text[i].y >= text[i - 1].y + STEP
                                                   : text[i].page == text[i - 1].page + 1)
          << "line " << i << " is out of order";
    }
    expectSharedBaselines();
  }

  // How many lines of `total` each page gets, the first with room for `room`.
  static std::vector<size_t> expectedPages(size_t total, size_t room) {
    std::vector<size_t> shares;
    while (total > 0) {
      const size_t here = total <= room ? total : total == room + 1 ? room - 1 : room;
      shares.push_back(here);
      total -= here;
      room = PAGE_LINES;
    }
    return shares;
  }
};

// The breaks that the rules allow, for every place of the paragraph on the page and every length up to three pages.
TEST_F(DropCapPagesTest, NoLineOfTheParagraphIsAloneAndTheLetterKeepsItsLines) {
  int carriedOne = 0;
  int movedWhole = 0;
  int threePages = 0;
  for (const int wordCount : {4, 9, 14, 20, 26, 31, 38, 45, 60, 90, 150, 200, 250, 300, 310, 320, 330}) {
    size_t paragraph = 0;
    for (int above = 0; above < PAGE_LINES; ++above) {
      SCOPED_TRACE(std::to_string(wordCount) + " words below " + std::to_string(above) + " lines");
      layOutAndFind(filler(above) + capParagraph(wordCount) + filler(3));
      if (above == 0) paragraph = text.size();
      ASSERT_EQ(text.size(), paragraph) << "a line was lost or added";
      EXPECT_EQ(fillerLines, static_cast<size_t>(above + 3));
      expectTheRules();

      size_t room = PAGE_LINES - above;
      const bool moves = room < CAP_LINES || (room == CAP_LINES && paragraph == CAP_LINES + 1);
      if (moves) room = PAGE_LINES;
      EXPECT_EQ(cap.page, moves ? 1 : 0);
      EXPECT_EQ(cap.y, (moves ? 0 : above * STEP) + (CAP_LINES - 1) * STEP + BODY_ASCENDER);
      const auto shares = expectedPages(paragraph, room);
      for (size_t i = 0; i < shares.size(); ++i) {
        EXPECT_EQ(linesOnPage(cap.page + static_cast<int>(i)), shares[i]) << "page " << i << " of the paragraph";
      }
      carriedOne += !moves && paragraph == room + 1;
      movedWhole += moves && room == PAGE_LINES && above == PAGE_LINES - CAP_LINES;
      threePages += shares.size() == 3 && shares[1] == PAGE_LINES - 1;
    }
  }
  EXPECT_GT(carriedOne, 3) << "no paragraph was one line longer than its page";
  EXPECT_GT(movedWhole, 0) << "no paragraph was its letter's lines and one more at the foot of a page";
  EXPECT_GT(threePages, 0) << "no paragraph gave a line of its second page to the third";
}

// Three lines beside the letter fit at the foot of the page and the fourth, the last, does not. The lines beside
// the letter can't leave it, so the whole paragraph opens the next page and this one ends three lines early.
TEST_F(DropCapPagesTest, LetterLinesAndOneMoreGoToTheNextPageTogether) {
  int wordCount = 4;
  do {
    layOutAndFind(capParagraph(++wordCount));
  } while (text.size() < CAP_LINES + 1);
  ASSERT_EQ(text.size(), CAP_LINES + 1u);

  layOutAndFind(filler(PAGE_LINES - CAP_LINES) + capParagraph(wordCount) + "<p>after</p>");
  expectTheRules();
  ASSERT_EQ(pages.size(), 2u);
  EXPECT_EQ(pages[0]->elements.size(), static_cast<size_t>(PAGE_LINES - CAP_LINES));
  ASSERT_EQ(pages[1]->elements.size(), CAP_LINES + 3u);
  EXPECT_EQ(pages[1]->elements[0]->getTag(), TAG_PageDropCap);
  EXPECT_EQ(cap.y, (CAP_LINES - 1) * STEP + BODY_ASCENDER);
  for (size_t i = 0; i < text.size(); ++i) {
    EXPECT_EQ(text[i].page, 1);
    EXPECT_EQ(text[i].y, static_cast<int>(i) * STEP);
  }
  EXPECT_EQ(pages[1]->elements.back()->yPos, (CAP_LINES + 1) * STEP) << "the next paragraph follows";

  // One line more above, and the paragraph has room for all its lines.
  layOutAndFind(filler(PAGE_LINES - CAP_LINES - 1) + capParagraph(wordCount));
  expectTheRules();
  EXPECT_EQ(pages.size(), 1u);
}

// A heading stays with the paragraph when the paragraph goes, and never ends a page.
TEST_F(DropCapPagesTest, HeadingGoesWithTheLetterAndItsLines) {
  int together = 0;
  for (const int wordCount : {4, 9, 14, 20, 26, 31, 38, 45, 60, 90, 330}) {
    size_t paragraph = 0;
    for (int above = 1; above < PAGE_LINES; ++above) {
      SCOPED_TRACE(std::to_string(wordCount) + " words below a heading and " + std::to_string(above) + " lines");
      layOutAndFind(filler(above) + "<h2>Heading</h2>" + capParagraph(wordCount) + filler(3));
      if (above == 1) paragraph = text.size();
      ASSERT_EQ(text.size(), paragraph);
      EXPECT_EQ(fillerLines, static_cast<size_t>(above + 3));
      expectTheRules();
      ASSERT_GE(heading.page, 0);
      EXPECT_EQ(heading.page, cap.page) << "the heading is not on the page of its text";
      EXPECT_EQ(text[0].y - heading.y, STEP - (BODY_ASCENDER - SMALL_ASCENDER)) << "right above the first line";
      // An empty line and the heading stand between the lines above and the paragraph.
      const int room = PAGE_LINES - above - 2;
      const bool moves = room < CAP_LINES || (room == CAP_LINES && paragraph == CAP_LINES + 1);
      EXPECT_EQ(cap.page, moves ? 1 : 0);
      if (moves) {
        EXPECT_EQ(heading.y, BODY_ASCENDER - SMALL_ASCENDER);
        EXPECT_EQ(pages[0]->elements.size(), static_cast<size_t>(above));
      }
      together += moves && room == CAP_LINES;
    }
  }
  EXPECT_GT(together, 0) << "no heading had to go along";
}

// Seven lines can't go to the next page together. The heading then keeps the letter and its lines, and the last
// line stands alone: a heading at the foot of a page without its text would be worse.
TEST_F(DropCapPagesTest, HeadingTooLongToMoveKeepsItsText) {
  int wordCount = 4;
  do {
    layOutAndFind(capParagraph(++wordCount));
  } while (text.size() < CAP_LINES + 1);
  std::string title;
  for (int i = 0; i < 40; ++i) title += "Heading ";
  int stayed = 0;
  for (int above = 1; above < PAGE_LINES; ++above) {
    SCOPED_TRACE(above);
    layOutAndFind(filler(above) + "<h2>" + title + "</h2>" + capParagraph(wordCount) + filler(3));
    ASSERT_EQ(caps, 1u);
    ASSERT_EQ(text.size(), CAP_LINES + 1u);
    size_t headingLines = 0;
    int lastHeadingPage = -1;
    for (size_t page = 0; page < pages.size(); ++page) {
      for (const auto& element : pages[page]->elements) {
        if (element->getTag() != TAG_PageLine) continue;
        const std::string word = static_cast<const PageLine&>(*element).getBlock()->wordText(0);
        if (word != "Heading" && word != "HEADING") continue;
        ++headingLines;
        lastHeadingPage = static_cast<int>(page);
      }
    }
    ASSERT_GE(headingLines, 4u) << "the heading is too short for this test";
    EXPECT_EQ(lastHeadingPage, cap.page) << "the heading ends a page";
    for (size_t i = 0; i < CAP_LINES; ++i) EXPECT_EQ(text[i].page, cap.page) << "line " << i << " left its letter";
    EXPECT_EQ(fillerLines, static_cast<size_t>(above + 3));
    expectSharedBaselines();
    stayed += text.back().page != cap.page;
  }
  EXPECT_EQ(stayed, 1) << "one place on the page leaves room for the lines beside the letter only";
}

TEST_F(DropCapPagesTest, PictureAboveStaysWhereItIs) {
  epub = std::make_shared<Epub>();
  epub->imageBytes = {'G', 'I', 'F', '8', '9', 'a', 100, 0, 44, 1};
  int nextPage = 0;
  int samePage = 0;
  for (const int wordCount : {9, 20, 26, 31, 38, 45, 60, 90, 150, 330}) {
    for (int above = 0; above <= 12; ++above) {
      SCOPED_TRACE(std::to_string(wordCount) + " words below a picture and " + std::to_string(above) + " lines");
      Epub::enableGifProbeForTest = true;
      layOutAndFind(filler(above) + "<div><img src='a.gif'/></div>" + capParagraph(wordCount) + filler(3));
      Epub::enableGifProbeForTest = false;
      EXPECT_EQ(fillerLines, static_cast<size_t>(above + 3));
      expectTheRules();
      ASSERT_GE(picture.page, 0);
      EXPECT_EQ(picture.page, above <= 11 ? 0 : 1) << "the picture moved";
      EXPECT_GE(cap.page, picture.page);
      if (cap.page == picture.page) {
        EXPECT_GE(text[0].y, picture.y + 300);
      } else {
        EXPECT_EQ(text[0].y, 0);
        EXPECT_EQ(pages[picture.page]->elements.back()->getTag(), TAG_PageImage);
      }
      nextPage += cap.page > picture.page;
      samePage += cap.page == picture.page;
    }
  }
  EXPECT_GT(nextPage, 0);
  EXPECT_GT(samePage, 0);
}

// A larger word in the second line needs more room than three lines. The letter then goes with all of its lines.
TEST_F(DropCapPagesTest, LinesThatGrowTakeTheirLetterAlong) {
  int moved = 0;
  for (const int wordCount : {20, 26, 45, 90}) {
    size_t paragraph = 0;
    for (int above = 10; above < PAGE_LINES; ++above) {
      SCOPED_TRACE(std::to_string(wordCount) + " words below " + std::to_string(above) + " lines");
      layOutAndFind(filler(above) + capParagraph(wordCount, "<span class='big'>drop</span> ") + filler(3));
      if (above == 10) paragraph = text.size();
      ASSERT_EQ(text.size(), paragraph) << "a line was lost or added";
      ASSERT_EQ(caps, 1u);
      EXPECT_EQ((cap.y - BODY_ASCENDER) % STEP, 0) << "the letter's baseline";
      for (size_t i = 0; i < std::min<size_t>(CAP_LINES, text.size()); ++i) {
        EXPECT_EQ(text[i].page, cap.page) << "line " << i << " left its letter";
      }
      if (text.size() >= 2 && text.front().page != text.back().page) {
        EXPECT_GE(linesOnPage(text.front().page), 2u);
        EXPECT_GE(linesOnPage(text.back().page), 2u);
      }
      EXPECT_EQ(fillerLines, static_cast<size_t>(above + 3));
      moved += cap.page == 1 && above <= PAGE_LINES - CAP_LINES;
    }
  }
  EXPECT_GT(moved, 0) << "the larger word never took the room of the last line beside the letter";
}

// Safe mode keeps CrossPoint's page breaks: a paragraph with a drop cap gives no line to the next page.
TEST_F(DropCapPagesTest, SafeModeBreaksAsCrossPointDoes) {
  int wordCount = 4;
  do {
    layOutAndFind(capParagraph(++wordCount));
  } while (text.size() < CAP_LINES + 1);
  lamplight::layoutOn = false;
  layOutAndFind(capParagraph(wordCount));
  const size_t paragraph = text.size();
  const int step = text.at(1).y - text.at(0).y;
  const int roomFor = (VIEWPORT_HEIGHT - BODY_HEIGHT) / step + 1;
  // The lines beside the letter end the page, and one more line follows.
  layOutAndFind(filler(roomFor - CAP_LINES) + capParagraph(wordCount));
  lamplight::layoutOn = true;
  ASSERT_EQ(text.size(), paragraph);
  ASSERT_EQ(caps, 1u);
  EXPECT_EQ(cap.page, 0);
  EXPECT_EQ(text[CAP_LINES - 1].page, 0);
  EXPECT_EQ(text.back().page, 1);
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
