#include <Epub.h>
#include <GfxRenderer.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "test/ScopedTempDir.h"

#define class struct
#define private public
#include "Epub/Page.h"
#include "Epub/parsers/ChapterHtmlSlimParser.h"
#undef private
#undef class

using lamplight::Note;
using lamplight::Notes;

namespace {

const std::string DAGGER = "\u2020", DOUBLE_DAGGER = "\u2021";

std::string html(const std::string& body) { return "<html><body>" + body + "</body></html>"; }

struct FakeBook {
  int chapter = 0;
  std::vector<std::string> files;  // 0.xhtml, 1.xhtml and so on
  std::map<int, size_t> bytesRead;

  Notes::Book book() {
    return {chapter,
            [this](const std::string& href) {
              const int file = atoi(href.c_str());
              return file < static_cast<int>(files.size()) ? file : -1;
            },
            [this](const int file, Print& out) {
              // In small pieces, as from the card: a word or a mark can be cut anywhere.
              const std::string text = html(files[file]);
              for (size_t at = 0; at < text.size(); at += 7) {
                const std::string piece = text.substr(at, 7);
                if (out.write(reinterpret_cast<const uint8_t*>(piece.data()), piece.size()) != piece.size()) return;
                bytesRead[file] += piece.size();
              }
            }};
  }
};

// The words of a note without the signs for styles.
std::string wordsOf(const Note& note) {
  std::string words;
  lamplight::forEachRun(note.text, [&](const std::string_view run, EpdFontFamily::Style, const bool newLine) {
    if (newLine && !words.empty()) words += '/';
    words += run;
  });
  return words;
}

class NotesTest : public ::testing::Test {
 protected:
  FakeBook files;
  Notes notes;

  void read(const std::string& chapter, const std::string& other = "") {
    files.files = {chapter, other};
    notes.read(files.book());
  }
  std::string mark(const char* href) {
    const Note* const note = notes.find(href);
    return note ? note->mark : "";
  }
  std::string text(const char* href) {
    const Note* const note = notes.find(href);
    return note ? wordsOf(*note) : "";
  }
};

std::string raised(const std::string& n) { return "<sup><a href=\"#n" + n + "\">" + n + "</a></sup>"; }
std::string typed(const std::string& n) { return "<a epub:type=\"noteref\" href=\"#n" + n + "\">" + n + "</a>"; }

TEST_F(NotesTest, MarksAreDaggersThenNumbers) {
  read("<p>One" + raised("1") + " two" + raised("2") + " three" + raised("3") + " one again" + raised("1") + " four" +
       raised("4") +
       "</p><ol><li id=\"n1\">A.</li><li id=\"n2\">B.</li><li id=\"n3\">C.</li><li id=\"n4\">D.</li></ol>");
  EXPECT_EQ(mark("#n1"), DAGGER);
  EXPECT_EQ(mark("#n2"), DOUBLE_DAGGER);
  EXPECT_EQ(mark("#n3"), "3");
  EXPECT_EQ(mark("#n4"), "4");
  EXPECT_EQ(text("#n3"), "C.");
}

TEST_F(NotesTest, ANoteThatTheBookDoesNotHaveGetsNoMark) {
  read("<p>One" + raised("1") + " two" + raised("2") + "</p><ol><li id=\"n2\">B.</li></ol>");
  EXPECT_EQ(mark("#n1"), "");
  EXPECT_EQ(mark("#n2"), DAGGER);
}

TEST_F(NotesTest, LinksOnWordsStayLinks) {
  read(
      "<p>See <a href=\"#n1\">the log</a> and <a href=\"#n1\">3 May</a>, chapter <a href=\"#n1\">12</a>.</p>"
      "<ol><li id=\"n1\">A.</li></ol>");
  EXPECT_EQ(notes.find("#n1"), nullptr);
}

TEST_F(NotesTest, ANotesOwnNumberIsNoMark) {
  read("<p id=\"r1\">Text.</p><p><a href=\"#r1\">1</a> A note that leads back.</p>");
  EXPECT_EQ(notes.find("#r1"), nullptr);
}

TEST_F(NotesTest, SignsAndBracketsAreMarks) {
  read(
      "<p>One<a href=\"#a\">*</a>, two <a href=\"#b\">[12]</a>, three<a href=\"#c\">\u00B2</a>.</p>"
      "<ol><li id=\"a\">A.</li><li id=\"b\">B.</li><li id=\"c\">C.</li></ol>");
  EXPECT_EQ(mark("#a"), DAGGER);
  EXPECT_EQ(mark("#b"), DOUBLE_DAGGER);
  EXPECT_EQ(mark("#c"), "3");
}

TEST_F(NotesTest, EndnotesOfAnotherFileComeWithoutTheWayBack) {
  read(
      "<p>The storm.<a href=\"1.xhtml#note-1\" epub:type=\"noteref\">1</a></p>"
      "<p>The song.<a href=\"1.xhtml#note-2\" epub:type=\"noteref\">2</a></p>",
      "<h2>Notes</h2><ol><li id=\"note-1\" epub:type=\"endnote\"><p>In <i>1852</i>. <a href=\"0.xhtml#r1\" "
      "epub:type=\"backlink\">\u21A9</a></p></li><li id=\"note-2\"><p>First.</p><p>Second.</p></li></ol>" +
          std::string(5000, ' ') + "<p>The end.</p>");
  EXPECT_EQ(text("1.xhtml#note-1"), "In 1852.");
  EXPECT_EQ(text("1.xhtml#note-2"), "First./Second.");
  EXPECT_LT(files.bytesRead[1], 1000u) << "reads no further than the last note";
}

TEST_F(NotesTest, StylesOfANoteStay) {
  read("<p>A" + raised("1") + "</p><ol><li id=\"n1\">See the <em>Log</em>, page 10<sup>9</sup>.</li></ol>");
  std::vector<std::pair<std::string, int>> runs;
  lamplight::forEachRun(notes.find("#n1")->text, [&](const std::string_view run, const EpdFontFamily::Style style,
                                                     bool) { runs.emplace_back(run, style); });
  const std::vector<std::pair<std::string, int>> expected = {{"See the ", EpdFontFamily::REGULAR},
                                                             {"Log", EpdFontFamily::ITALIC},
                                                             {", page 10", EpdFontFamily::REGULAR},
                                                             {"9", EpdFontFamily::SUP},
                                                             {".", EpdFontFamily::REGULAR}};
  EXPECT_EQ(runs, expected);
}

TEST_F(NotesTest, TheBooksOwnNumberIsNotSaidTwice) {
  read("<p>A" + typed("1") + typed("2") + typed("3") + typed("4") + typed("5") +
       "</p>"
       "<aside id=\"n1\"><p>1. First.</p></aside><aside id=\"n2\"><p><a href=\"#r2\">2</a> Second.</p></aside>"
       "<aside id=\"n3\"><p><sup>3</sup> Third.</p></aside><aside id=\"n4\"><p>[4] Fourth.</p></aside>"
       "<aside id=\"n5\"><p>5 May 1852.</p></aside>");
  EXPECT_EQ(text("#n1"), "First.");
  EXPECT_EQ(text("#n2"), "Second.");
  EXPECT_EQ(text("#n3"), "Third.");
  EXPECT_EQ(text("#n4"), "Fourth.");
  EXPECT_EQ(text("#n5"), "5 May 1852.");
}

TEST_F(NotesTest, OnlyAWholeNoteHasText) {
  read("<p>A" + typed("1") + typed("2") + typed("3") + typed("4") +
       "</p>"
       "<div><p id=\"n1\">Goes on.</p><p>In a second paragraph.</p></div>"
       "<div><p id=\"n2\">Whole.</p></div>"
       "<div id=\"n3\"><p>With a table.</p><table><tr><td>1</td></tr></table></div>"
       "<div id=\"n4\"><p>" +
       std::string(1000, 'x') + "</p></div>");
  EXPECT_EQ(text("#n1"), "");
  EXPECT_EQ(text("#n2"), "Whole.");
  EXPECT_EQ(text("#n3"), "");
  EXPECT_EQ(text("#n4"), "");
  EXPECT_EQ(mark("#n1"), DAGGER);
  EXPECT_EQ(mark("#n4"), "4");
}

TEST_F(NotesTest, AnIdOnTheLinkAtTheStartOfANoteFindsTheNote) {
  read(
      "<p>A<sup><a id=\"r1\" href=\"#n1\">1</a></sup> b<sup><a id=\"r2\" href=\"#n2\">2</a></sup></p>"
      "<p><a id=\"n1\" href=\"#r1\">1</a>. First.</p><p><a id=\"n2\" href=\"#r2\">2</a>. Second.</p>");
  EXPECT_EQ(text("#n1"), "First.");
  EXPECT_EQ(text("#n2"), "Second.");
}

TEST_F(NotesTest, AnAsideOfTheChapterIsKnownByItsId) {
  read("<p>A" + typed("1") + typed("2") +
       "</p><aside epub:type=\"footnote\" id=\"n1\"><p>One.</p></aside>"
       "<aside id=\"n2\"><p>Two.</p></aside>");
  EXPECT_TRUE(notes.isAside("n1"));
  EXPECT_FALSE(notes.isAside("n2"));
  EXPECT_FALSE(notes.isAside("n3"));
}

TEST_F(NotesTest, DamagedFilesDoNoHarm) {
  read("<p>A" + typed("1") + "<p>not closed" + raised("2"), "");
  EXPECT_EQ(mark("#n1"), "");
}

// The link around the paragraph of the first note adds a second mark while that note is read.
TEST_F(NotesTest, AMarkAddedWhileANoteIsReadDoesNoHarm) {
  read("<p>A" + typed("1") + "</p><div><a epub:type=\"noteref\" href=\"#n2\"><p id=\"n1\">2</p></a></div>");
  EXPECT_EQ(mark("#n1"), DAGGER);
}

constexpr int STEP = 34;
constexpr int NOTE_STEP = 28;
constexpr int BODY_ASCENDER = 32;
constexpr int BODY_HEIGHT = 43;
constexpr int NOTE_FONT = 87;  // 13/15 of the body size
constexpr int NOTE_ASCENDER = 28;
constexpr int VIEWPORT_HEIGHT = 19 * STEP + BODY_HEIGHT;
constexpr int LAST_BASELINE = 19 * STEP + BODY_ASCENDER;

class PageNotesTest : public ::testing::Test {
 protected:
  const ScopedTempDir dir;
  std::string path;
  GfxRenderer renderer;
  CssParser css{"/tmp"};
  FakeBook files;
  Notes notes;
  std::vector<std::unique_ptr<Page>> pages;
  std::vector<std::pair<std::string, uint16_t>> anchors;

  void SetUp() override {
    renderer.fontLineHeights = {{0, BODY_HEIGHT}, {NOTE_FONT, 37}};
    renderer.fontSizePixels = {{0, 31.0f}, {NOTE_FONT, 27.0f}};
    renderer.fontAscenders = {{0, BODY_ASCENDER}, {NOTE_FONT, NOTE_ASCENDER}};
    renderer.fontMap.emplace(NOTE_FONT, EpdFontFamily(12, nullptr));
    renderer.setFontVariantProvider(
        {&renderer, [](void*, int, const float scale) { return static_cast<int>(scale * 100 + 0.5f); }});
  }

  void layOut(const std::string& body) {
    files.files = {body, ""};
    notes.read(files.book());
    path = (dir.path() / "chapter.xhtml").string();
    HalFile file;
    ASSERT_TRUE(file.open(path.c_str(), "wb"));
    const std::string text = html(body);
    file.write(text.data(), text.size());
    file.close();
    ChapterHtmlSlimParser parser{nullptr, path, renderer, 0,  1.1f, false, 0,       424, VIEWPORT_HEIGHT, false, false,
                                 {},      true, "",       "", 0,    {},    nullptr, &css};
    parser.setNotes(&notes);
    parser.completePageFn = [this](std::unique_ptr<Page> page, uint16_t, uint16_t, uint32_t) {
      pages.push_back(std::move(page));
    };
    ASSERT_TRUE(parser.parseAndBuildPages());
    for (const auto& [anchor, page] : parser.anchorData) anchors.emplace_back(anchor, page);
  }

  std::vector<const PageLine*> linesOf(const Page& page, const PageElementTag tag) const {
    std::vector<const PageLine*> found;
    for (const auto& element : page.elements) {
      if (element->getTag() == tag) found.push_back(static_cast<const PageLine*>(element.get()));
    }
    return found;
  }
  static int baseline(const PageLine& line) {
    return line.yPos + (line.getBlock()->blockFontId(0) == NOTE_FONT ? NOTE_ASCENDER : BODY_ASCENDER);
  }
  // All words of the pages in one tag.
  std::string text(const PageElementTag tag) const {
    std::string all;
    for (const auto& page : pages) {
      for (const PageLine* line : linesOf(*page, tag)) {
        const TextBlock& block = *line->getBlock();
        for (size_t i = 0; i < block.wordCount(); ++i) all += std::string(block.wordText(i)) + " ";
      }
    }
    return all;
  }

  static std::string lines(const int count) {
    std::string text;
    for (int i = 0; i < count; ++i) text += "<p>Line.</p>";
    return text;
  }
  static std::string note(const std::string& n, const std::string& body) {
    return "<aside epub:type=\"footnote\" id=\"n" + n + "\"><p>" + body + "</p></aside>";
  }
};

TEST_F(PageNotesTest, ANoteStandsAtTheFootOfThePageWithItsMark) {
  layOut("<p>Marked" + typed("1") + " here.</p>" + lines(30) + note("1", "Short."));
  ASSERT_EQ(pages.size(), 2u);
  const auto below = linesOf(*pages[0], TAG_PageNoteLine);
  ASSERT_EQ(below.size(), 1u);
  EXPECT_EQ(baseline(*below[0]), LAST_BASELINE);
  EXPECT_TRUE(below[0]->getBlock()->ruleAbove);
  EXPECT_EQ(text(TAG_PageNoteLine), DAGGER + " Short. ");
  // Two of twenty lines make room, and nothing of the text is lost or said twice.
  EXPECT_EQ(linesOf(*pages[0], TAG_PageLine).size(), 18u);
  EXPECT_EQ(linesOf(*pages[1], TAG_PageLine).size(), 31u - 18u);
  EXPECT_EQ(pages[0]->links.size(), 0u);
  EXPECT_EQ(anchors, (std::vector<std::pair<std::string, uint16_t>>{{"n1", 0}}));
}

TEST_F(PageNotesTest, NotesOfOnePageStandTogether) {
  layOut("<p>One" + typed("1") + " two" + typed("2") + "</p>" + lines(3) + "<p>Three" + typed("3") + "</p>" +
         lines(30) + note("1", "A.") + note("2", "B.") + note("3", "C."));
  const auto below = linesOf(*pages[0], TAG_PageNoteLine);
  ASSERT_EQ(below.size(), 3u);
  EXPECT_EQ(baseline(*below[2]), LAST_BASELINE);
  EXPECT_EQ(baseline(*below[1]), LAST_BASELINE - NOTE_STEP);
  EXPECT_EQ(baseline(*below[0]), LAST_BASELINE - 2 * NOTE_STEP);
  EXPECT_TRUE(below[0]->getBlock()->ruleAbove);
  EXPECT_FALSE(below[1]->getBlock()->ruleAbove);
  const auto body = linesOf(*pages[0], TAG_PageLine);
  EXPECT_LE(baseline(*body.back()) + 20, baseline(*below[0]) - 28);
}

TEST_F(PageNotesTest, ANoteWithNoRoomBelowItsMarkStaysInTheText) {
  layOut(lines(19) + "<p>Marked" + typed("1") + "</p>" + lines(3) + note("1", "Short."));
  EXPECT_EQ(text(TAG_PageNoteLine), "");
  // The page is as full as without a note, and the mark leads to it.
  EXPECT_EQ(linesOf(*pages[0], TAG_PageLine).size(), 20u);
  ASSERT_EQ(pages[0]->links.size(), 1u);
  EXPECT_STREQ(pages[0]->links[0].href, "#n1");
  EXPECT_NE(text(TAG_PageLine).find("Short."), std::string::npos);
  EXPECT_EQ(anchors, (std::vector<std::pair<std::string, uint16_t>>{{"n1", 1}}));
}

TEST_F(PageNotesTest, ANoteOfMoreThanHalfAPageStaysInTheText) {
  std::string much;
  for (int i = 0; i < 120; ++i) much += "seven77 ";
  layOut("<p>Marked" + typed("1") + "</p>" + lines(30) + note("1", much.substr(0, 890)));
  EXPECT_EQ(text(TAG_PageNoteLine), "");
  EXPECT_EQ(linesOf(*pages[0], TAG_PageLine).size(), 20u);
}

TEST_F(PageNotesTest, ANoteGoesWithItsLineToTheNextPage) {
  // The heading and the first line of its paragraph can't stay alone at the end of the page.
  std::string words;
  for (int i = 0; i < 40; ++i) words += "word ";
  layOut(lines(16) + "<h3>Heading" + typed("1") + "</h3><p>" + words + "</p>" + lines(30) + note("1", "Short."));
  ASSERT_GE(pages.size(), 2u);
  size_t withHeading = pages.size();
  for (size_t i = 0; i < pages.size(); ++i) {
    for (const PageLine* line : linesOf(*pages[i], TAG_PageLine)) {
      if (std::string(line->getBlock()->wordText(0)) == "Heading") withHeading = i;
    }
  }
  ASSERT_LT(withHeading, pages.size());
  for (size_t i = 0; i < pages.size(); ++i) {
    EXPECT_EQ(linesOf(*pages[i], TAG_PageNoteLine).size(), i == withHeading ? 1u : 0u) << "page " << i;
  }
}

TEST_F(PageNotesTest, TextNeverRunsIntoTheNotes) {
  std::string body, all;
  for (int i = 0; i < 90; ++i) {
    const std::string n = std::to_string(i);
    body += "<p>";
    for (int w = 0; w < 5 + i * 7 % 60; ++w) body += "t" + n + "w" + std::to_string(w) + " ";
    body += (i % 3 == 0 ? typed(n) : "") + "</p>";
    if (i % 3 != 0) continue;
    std::string words;
    for (int w = 0; w < 1 + i % 50; ++w) words += "n" + n + "w" + std::to_string(w) + " ";
    all += note(n, words);
  }
  layOut(body + all);
  int shown = 0;
  for (const auto& page : pages) {
    const auto above = linesOf(*page, TAG_PageLine);
    const auto below = linesOf(*page, TAG_PageNoteLine);
    if (below.empty()) continue;
    ++shown;
    EXPECT_EQ(baseline(*below.back()), LAST_BASELINE);
    ASSERT_FALSE(above.empty());
    EXPECT_LE(baseline(*above.back()) + 20, baseline(*below.front()) - 28);
  }
  EXPECT_GT(shown, 5);
  // Every word of the text and of the notes is there once.
  const std::string everything = text(TAG_PageLine) + text(TAG_PageNoteLine);
  for (int i = 0; i < 90; ++i) {
    for (const char* kind : {"t", "n"}) {
      if (*kind == 'n' && i % 3 != 0) continue;
      for (int w = 0; w < (*kind == 't' ? 5 + i * 7 % 60 : 1 + i % 50); ++w) {
        const std::string word = " " + std::string(kind) + std::to_string(i) + "w" + std::to_string(w);
        size_t count = 0;
        for (size_t at = (" " + everything).find(word); at != std::string::npos;
             at = (" " + everything).find(word, at + 1)) {
          if (!isdigit(static_cast<unsigned char>((" " + everything)[at + word.size()]))) ++count;
        }
        EXPECT_EQ(count, 1u) << word;
      }
    }
  }
}

}  // namespace
