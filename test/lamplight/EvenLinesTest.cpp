#include <Epub/Epub/LampLayout.h>
#include <Epub/Epub/ParsedText.h>
#include <Epub/Epub/blocks/TextBlock.h>
#include <Epub/Epub/hyphenation/Hyphenator.h>
#include <GfxRenderer.h>
#include <Utf8.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "AlegreyaAdvances.h"

// Refuses the blocks that ParsedText keeps its words in.
static bool refuseWordStore = false;
void* operator new[](const size_t size, const std::nothrow_t&) noexcept {
  return refuseWordStore && size == 2048 ? nullptr : malloc(size);
}
void operator delete[](void* block) noexcept { free(block); }
void operator delete[](void* block, size_t) noexcept { free(block); }

namespace {

constexpr int WIDTH = 424;

const char* const PROSE[] = {
    "It was the best of times, it was the worst of times, it was the age of wisdom, it was the age of foolishness, it "
    "was the epoch of belief, it was the epoch of incredulity, it was the season of Light, it was the season of "
    "Darkness, it was the spring of hope, it was the winter of despair, we had everything before us, we had nothing "
    "before us, we were all going direct to Heaven, we were all going direct the other way – in short, the period was "
    "so far like the present period, that some of its noisiest authorities insisted on its being received, for good or "
    "for evil, in the superlative degree of comparison only.",
    "Call me Ishmael. Some years ago—never mind how long precisely—having little or no money in my purse, and nothing "
    "particular to interest me on shore, I thought I would sail about a little and see the watery part of the world. "
    "It is a way I have of driving off the spleen and regulating the circulation. Whenever I find myself growing grim "
    "about the mouth; whenever it is a damp, drizzly November in my soul; whenever I find myself involuntarily pausing "
    "before coffin warehouses, and bringing up the rear of every funeral I meet; and especially whenever my hypos get "
    "such an upper hand of me, that it requires a strong moral principle to prevent me from deliberately stepping into "
    "the street, and methodically knocking people’s hats off—then, I account it high time to get to sea as soon as I "
    "can.",
    "It is a truth universally acknowledged, that a single man in possession of a good fortune, must be in want of a "
    "wife. However little known the feelings or views of such a man may be on his first entering a neighbourhood, this "
    "truth is so well fixed in the minds of the surrounding families, that he is considered as the rightful property "
    "of some one or other of their daughters.",
    "“My dear Mr. Bennet,” said his lady to him one day, “have you heard that Netherfield Park is let at last?” Mr. "
    "Bennet replied that he had not. “But it is,” returned she; “for Mrs. Long has just been here, and she told me all "
    "about it.”",
};

struct Line {
  std::vector<std::string> words;
  std::vector<int> x;
  std::vector<int> width;
  int right() const { return x.back() + width.back(); }
};

struct Page {
  GfxRenderer renderer;
  BlockStyle style;
  bool hyphenate = true;
  std::vector<Line> lines;

  Page() {
    Hyphenator::setPreferredLanguage("en");
    renderer.fontLineHeights[0] = 31;
    renderer.spaceAdvance = 6;
    renderer.glyphAdvance = [](const uint32_t cp) {
      return cp == ' ' ? 6 : ALEGREYA_15PT.count(cp) ? ALEGREYA_15PT.at(cp) : 15;
    };
    style.alignment = CssTextAlign::Justify;
    style.textIndentDefined = true;
  }

  std::unique_ptr<ParsedText> paragraph(const std::string& text) const {
    auto parsed = std::make_unique<ParsedText>(hyphenate, false, style, 5);
    std::istringstream in(text);
    std::string word;
    while (in >> word) parsed->addWord(word, EpdFontFamily::REGULAR);
    return parsed;
  }

  void set(ParsedText& text, const int width = WIDTH, const size_t maxLines = SIZE_MAX, const bool last = true) {
    text.layoutAndExtractLines(
        renderer, 0, static_cast<uint16_t>(width),
        [&](std::unique_ptr<TextBlock> block, auto) {
          auto& line = lines.emplace_back();
          for (uint16_t i = 0; i < block->wordCount(); ++i) {
            line.words.emplace_back(block->wordText(i));
            line.x.push_back(block->wordXpos(i));
            line.width.push_back(renderer.getTextAdvanceX(0, block->wordText(i), EpdFontFamily::REGULAR));
          }
        },
        last, 0, 100, maxLines);
  }
};

bool endsWithHyphen(const Line& line) { return line.words.back().back() == '-'; }

// Gaps between words; words that touch (an em dash and what follows it) have none.
std::vector<int> gapsOf(const Line& line) {
  std::vector<int> gaps;
  for (size_t i = 1; i < line.x.size(); ++i) {
    const int gap = line.x[i] - line.x[i - 1] - line.width[i - 1];
    if (gap != 0) gaps.push_back(gap);
  }
  return gaps;
}

std::string letters(const std::string& text) {
  std::string out;
  for (const char c : text) {
    if (c != ' ' && c != '-') out += c;
  }
  return out;
}

std::string letters(const std::vector<Line>& lines) {
  std::string out;
  for (const auto& line : lines) {
    for (const auto& word : line.words) out += word;
  }
  return letters(out);
}

int hangOf(const std::string& word) {
  const auto ends = [&](const char* mark) { return word.size() >= strlen(mark) && word.ends_with(mark); };
  if (ends(".") || ends(",")) return ALEGREYA_15PT.at('.') * 55 / 100;
  if (ends("-")) return ALEGREYA_15PT.at('-') / 2;
  if (ends("’")) return ALEGREYA_15PT.at(0x2019) / 2;
  if (ends("”")) return ALEGREYA_15PT.at(0x201d) * 45 / 100;
  if (ends(":") || ends(";")) return ALEGREYA_15PT.at(':') * 35 / 100;
  return 0;
}

}  // namespace

TEST(EvenLines, EveryLineButTheLastReachesTheEdgeToThePixel) {
  for (const char* text : PROSE) {
    Page page;
    page.set(*page.paragraph(text));
    ASSERT_GT(page.lines.size(), 3u);
    for (size_t i = 0; i + 1 < page.lines.size(); ++i) {
      const auto& line = page.lines[i];
      EXPECT_EQ(line.right(), WIDTH + hangOf(line.words.back())) << "line " << i << " ends " << line.words.back();
    }
    EXPECT_LE(page.lines.back().right(), WIDTH);
    EXPECT_EQ(letters(page.lines), letters(std::string(text)));
  }
}

TEST(EvenLines, SpacesStayReadableAndEven) {
  std::vector<int> all;
  int hyphens = 0;
  size_t lines = 0;
  for (const char* text : PROSE) {
    Page page;
    page.set(*page.paragraph(text));
    int run = 0;
    for (size_t i = 0; i < page.lines.size(); ++i) {
      const auto& line = page.lines[i];
      const auto gaps = gapsOf(line);
      if (!gaps.empty()) {
        const auto [low, high] = std::minmax_element(gaps.begin(), gaps.end());
        EXPECT_GE(*low, 6);
        EXPECT_LE(*high - *low, 1) << "spaces on one line differ by at most a pixel";
        if (i + 1 < page.lines.size()) all.insert(all.end(), gaps.begin(), gaps.end());
      }
      run = endsWithHyphen(line) ? run + 1 : 0;
      hyphens += endsWithHyphen(line);
      EXPECT_LE(run, 2);
      ++lines;
    }
  }
  std::sort(all.begin(), all.end());
  const auto wide = std::count_if(all.begin(), all.end(), [](const int gap) { return gap > 18; });
  RecordProperty("median_gap", all[all.size() / 2]);
  std::printf("median gap %d px, widest %d px, over 18 px %.1f%%, hyphenated lines %.1f%%\n", all[all.size() / 2],
              all.back(), 100.0 * wide / all.size(), 100.0 * hyphens / lines);
  EXPECT_LE(wide * 100, static_cast<long>(all.size()) * 15);
}

TEST(EvenLines, OpeningQuotesHangInTheLeftMargin) {
  Page page;
  page.style.textIndent = 0;
  auto text = page.paragraph(PROSE[3]);
  text->suppressFirstLineIndent();
  page.set(*text);
  EXPECT_EQ(page.lines[0].x[0], -(ALEGREYA_15PT.at(0x201c) * 45 / 100));
}

TEST(EvenLines, AddedHyphensLeaveTwoLettersBeforeAndThreeAfter) {
  for (const char* text : PROSE) {
    for (int width = 160; width <= WIDTH; width += 8) {
      Page page;
      page.set(*page.paragraph(text), width);
      for (size_t i = 0; i + 1 < page.lines.size(); ++i) {
        if (!endsWithHyphen(page.lines[i])) continue;
        const auto count = [](const std::string& w) {
          return std::count_if(w.begin(), w.end(), [](const unsigned char c) { return std::isalpha(c); });
        };
        EXPECT_GE(count(page.lines[i].words.back()), 2);
        EXPECT_GE(count(page.lines[i + 1].words.front()), 3);
      }
    }
  }
}

// A drop cap sets three narrow lines first; what follows goes on at full width.
TEST(EvenLines, NothingIsLostWhenTheWidthChangesPartWay) {
  for (const char* text : PROSE) {
    for (int narrow = 330; narrow < 400; ++narrow) {
      Page page;
      auto parsed = page.paragraph(text);
      parsed->suppressFirstLineIndent();
      page.set(*parsed, narrow, 3);
      ASSERT_EQ(page.lines.size(), 3u);
      if (parsed->isEmpty()) continue;
      page.set(*parsed);
      EXPECT_EQ(letters(page.lines), letters(std::string(text)));
      int run = 0;
      for (const auto& line : page.lines) {
        run = endsWithHyphen(line) ? run + 1 : 0;
        EXPECT_LE(run, 2);
      }
    }
  }
}

// Long paragraphs are set in parts, each time holding back the last line.
TEST(EvenLines, NothingIsLostWhenAParagraphIsSetInParts) {
  std::string text;
  for (const char* part : PROSE) text += std::string(part) + " ";
  std::istringstream in(text);
  Page page;
  auto parsed = page.paragraph("");
  std::string word;
  size_t added = 0;
  while (in >> word) {
    parsed->addWord(word, EpdFontFamily::REGULAR);
    if (++added % 90 == 0) page.set(*parsed, WIDTH, SIZE_MAX, false);
  }
  page.set(*parsed);
  EXPECT_EQ(letters(page.lines), letters(text));
  for (size_t i = 0; i + 1 < page.lines.size(); ++i) {
    EXPECT_EQ(page.lines[i].right(), WIDTH + hangOf(page.lines[i].words.back())) << i;
  }
}

TEST(EvenLines, NarrowColumnsAreRaggedWithPlainSpaces) {
  Page page;
  auto parsed = page.paragraph(PROSE[2]);
  parsed->setRaggedIfNarrow(ParsedText::narrowestJustified(page.renderer, 0), 300);
  page.set(*parsed, 300);
  for (const auto& line : page.lines) {
    EXPECT_LE(line.right(), 300);
    for (const int gap : gapsOf(line)) EXPECT_EQ(gap, 7);
  }
  EXPECT_EQ(letters(page.lines), letters(std::string(PROSE[2])));
}

TEST(EvenLines, FifteenPointAtFullWidthStaysJustified) {
  Page page;
  auto parsed = page.paragraph(PROSE[2]);
  parsed->setRaggedIfNarrow(ParsedText::narrowestJustified(page.renderer, 0), WIDTH);
  EXPECT_EQ(parsed->getBlockStyle().alignment, CssTextAlign::Justify);
}

TEST(EvenLines, AWordWiderThanTheLineStillGetsSet) {
  Page page;
  const std::string text =
      "See https://example.org/a/very/long/address/that/does/not/fit/on/any/line/of/this/page for more.";
  page.set(*page.paragraph(text));
  EXPECT_EQ(letters(page.lines), letters(text));
}

// Found in review: one hopeless line used to cost so much that nothing after it counted.
TEST(EvenLines, OneBadLineDoesNotSpoilTheRest) {
  const std::string rest =
      "and then read the rest of the story, which goes on for a good while and tells how the old lighthouse keeper "
      "came down to the harbour every evening to count the boats as they came home from the fishing grounds.";
  const auto widestBelow = [](const Page& page, const size_t line) {
    int widest = 0;
    for (size_t i = line; i + 1 < page.lines.size(); ++i) {
      for (const int gap : gapsOf(page.lines[i])) widest = std::max(widest, gap);
    }
    return widest;
  };
  Page plain;
  plain.set(*plain.paragraph(rest));
  Page page;
  page.set(*page.paragraph("See 3141592653589793238462643383 " + rest));
  EXPECT_LE(widestBelow(page, 2), widestBelow(plain, 0) + 2);
}

TEST(EvenLines, AddressesBreakWithoutAHyphen) {
  for (int width = 200; width <= WIDTH; width += 2) {
    Page page;
    page.hyphenate = width % 4 == 0;  // they need no hyphens, so they break either way
    const std::string address = "https://www.example.org/notes/the_long_way/round.html?page=12#end";
    page.set(*page.paragraph("The whole story is at " + address + " for those who want it."), width);
    std::string text;
    for (const Line& line : page.lines) {
      for (const auto& word : line.words) text += word;
      for (const int gap : gapsOf(line)) EXPECT_LE(gap, 6 * 7) << width;
    }
    EXPECT_NE(text.find(address), std::string::npos) << width << ": " << text;
  }
}

// Found in review: a full stop in another style, or a note mark, hid the word it belongs to.
TEST(EvenLines, TheLastLineIsNeverHalfAWord) {
  const std::string start =
      "He looked up from the table and said that the whole affair had been, from the first day to the very last one, "
      "entirely ";
  int checked = 0;
  for (const char* word : {"representative", "characteristically", "extraordinary", "communication", "incomprehensible",
                           "understanding", "disappointment"}) {
    for (int width = 380; width <= WIDTH; ++width) {
      for (const char* tail : {"", ".", "12"}) {
        Page page;
        auto parsed = page.paragraph(start + word);
        if (*tail) parsed->addWord(tail, EpdFontFamily::REGULAR, false, true);
        page.set(*parsed, width);
        const Line& above = page.lines[page.lines.size() - 2];
        EXPECT_FALSE(endsWithHyphen(above) && gapsOf(page.lines.back()).empty())
            << word << tail << " at " << width << ": " << page.lines.back().words.front();
        ++checked;
      }
    }
  }
  EXPECT_EQ(checked, 7 * 45 * 3);
}

TEST(EvenLines, NoBreakSpacesAreAsWideAsTheOthers) {
  for (int width = 380; width <= 460; ++width) {
    Page page;
    auto parsed = page.paragraph("The distance from here to the coast is about 200");
    parsed->addWord(" ", EpdFontFamily::REGULAR, false, true);
    parsed->addWord("km", EpdFontFamily::REGULAR, false, true);
    std::istringstream in("and the road takes a long way round by the hills before it gets to the sea and the harbour");
    std::string word;
    while (in >> word) parsed->addWord(word, EpdFontFamily::REGULAR);
    page.set(*parsed, width);
    for (const Line& line : page.lines) {
      for (size_t i = 1; i + 1 < line.words.size(); ++i) {
        if (line.words[i] == " ") EXPECT_GE(line.x[i + 1] - line.x[i - 1] - line.width[i - 1], 6) << width;
      }
    }
  }
}

// Wide faces reach 32 letters later than Alegreya does.
TEST(EvenLines, RaggedStartsAtThirtyTwoLettersInAnyFace) {
  Page page;
  const auto alegreya = page.renderer.glyphAdvance;
  page.renderer.glyphAdvance = [alegreya](const uint32_t cp) { return alegreya(cp) * 118 / 100; };
  auto parsed = page.paragraph(PROSE[2]);
  parsed->setRaggedIfNarrow(ParsedText::narrowestJustified(page.renderer, 0), WIDTH);
  EXPECT_EQ(parsed->getBlockStyle().alignment, CssTextAlign::Left);
  parsed = page.paragraph(PROSE[2]);
  parsed->setRaggedIfNarrow(ParsedText::narrowestJustified(page.renderer, 0), WIDTH * 118 / 100);
  EXPECT_EQ(parsed->getBlockStyle().alignment, CssTextAlign::Justify);
}

// Such a word used to send the whole paragraph to a breaker that does not count hyphens.
TEST(EvenLines, AWordWiderThanTheLineKeepsTheRules) {
  for (int width = 380; width <= WIDTH; width += 4) {
    Page page;
    const std::string text = std::string(PROSE[0]) + " Donaudampfschifffahrtselektrizitätenhauptbetriebswerkbau " +
                             PROSE[2] + " " + PROSE[1];
    page.set(*page.paragraph(text), width);
    EXPECT_EQ(letters(page.lines), letters(text));
    int run = 0;
    for (const Line& line : page.lines) {
      run = endsWithHyphen(line) ? run + 1 : 0;
      EXPECT_LE(run, 2) << width;
    }
  }
}

// With hyphenation off, or a word without any place for a hyphen, the rest of the paragraph used to
// go to a breaker that fills one line at a time.
TEST(EvenLines, AWordWiderThanTheLineLeavesTheOtherLinesEven) {
  const std::string letters100 =
      "bababadalgharaghtakamminarronnkonnbronntonnerronntuonnthunntrovarrhounawnskawntoohoohoord"
      "enenthurnuk";
  const std::string wide[] = {
      "Donaudampfschifffahrtselektrizitätenhauptbetriebswerkbau",
      letters100,
      "3141592653589793238462643383279502884197169399375105820974944592307816406286",
      "https://example.org/9f86d081884c7d659a2feaa0c55ad015a3bf4f1b2b0b822cd15d6c15b0f00a08/index.html",
      std::string(90, 'A'),
  };
  const auto widest = [](const Page& page) {
    int gap = 0;
    for (size_t i = 0; i + 1 < page.lines.size(); ++i) {
      const auto gaps = gapsOf(page.lines[i]);
      if (!gaps.empty()) gap = std::max(gap, *std::max_element(gaps.begin(), gaps.end()));
    }
    return gap;
  };
  for (const std::string& word : wide) {
    for (const bool hyphenate : {false, true}) {
      for (int width = 380; width <= WIDTH; width += 4) {
        Page page;
        page.hyphenate = hyphenate;
        const std::string text = std::string(PROSE[2]) + " " + word + " " + PROSE[0];
        page.set(*page.paragraph(text), width);
        ASSERT_EQ(::letters(page.lines), ::letters(text)) << width;
        Page plain;
        plain.hyphenate = hyphenate;
        plain.set(*plain.paragraph(std::string(PROSE[2]) + " " + PROSE[0]), width);
        EXPECT_LE(widest(page), std::max(widest(plain) * 3 / 2, 6 * 7)) << word << " at " << width;
        int run = 0;
        for (const Line& line : page.lines) {
          EXPECT_LE(line.right(), width + hangOf(line.words.back())) << word;
          run = endsWithHyphen(line) ? run + 1 : 0;
          EXPECT_LE(run, 2) << word;
          if (hyphenate || !endsWithHyphen(line)) continue;
          // Only the wide word is split, and only where it has room for a hyphen.
          EXPECT_NE(word.find(line.words.back().substr(0, line.words.back().size() - 1)), std::string::npos);
          EXPECT_EQ(word.find("example"), std::string::npos);
        }
      }
    }
  }
}

// The lines beside a drop cap are chosen together with the wide ones below.
TEST(EvenLines, LinesBesideADropCapAreChosenWithTheRest) {
  std::vector<int> widest;
  for (const char* text : PROSE) {
    for (int narrow = 310; narrow < 350; narrow += 2) {
      Page page;
      auto parsed = page.paragraph(text);
      parsed->suppressFirstLineIndent();
      parsed->setWidthBelow(WIDTH);
      page.set(*parsed, narrow, 3);
      for (const Line& line : page.lines) {
        const auto gaps = gapsOf(line);
        widest.push_back(gaps.empty() ? narrow : *std::max_element(gaps.begin(), gaps.end()));
      }
      if (!parsed->isEmpty()) page.set(*parsed);
      EXPECT_EQ(letters(page.lines), letters(std::string(text)));
    }
  }
  const auto wide = std::count_if(widest.begin(), widest.end(), [](const int gap) { return gap > 24; });
  std::printf("beside the cap: %.1f%% of lines have a gap over 24 px\n", 100.0 * wide / widest.size());
  EXPECT_LE(wide * 100, static_cast<long>(widest.size()) * 18);
}

// Titles and standfirsts: lines of about the same length, and whole words.
TEST(EvenLines, CenteredLinesAreBalancedAndWhole) {
  for (const char* text :
       {"Why the cost of building anything at all has risen for fifty years and what would bring it down",
        "The lighthouse keepers of the northern islands and their extraordinary correspondence",
        "A short history of refrigeration"}) {
    for (int width = 232; width <= WIDTH; width += 8) {
      Page page;
      page.style.alignment = CssTextAlign::Center;
      page.set(*page.paragraph(text), width);
      int shortest = width;
      int longest = 0;
      for (const Line& line : page.lines) {
        EXPECT_FALSE(endsWithHyphen(line)) << width;
        EXPECT_LE(std::abs(line.x[0] - (width - line.right())), 1) << width;
        shortest = std::min(shortest, line.right() - line.x[0]);
        longest = std::max(longest, line.right() - line.x[0]);
      }
      EXPECT_EQ(letters(page.lines), letters(std::string(text)));
      EXPECT_GE(shortest * 100, longest * 35) << text << " at " << width;
    }
  }
}

// No memory for the second half of a split word: the paragraph is plainer, and whole.
TEST(EvenLines, RunningOutOfMemoryLosesNothing) {
  const char* const words[] = {"characteristically", "of", "incomprehensibilities", "the",
                               "representative",     "a",  "internationalization"};
  for (int width = 100; width <= WIDTH; width += 20) {
    for (size_t pad = 0; pad < 40; ++pad) {
      Page page;
      auto parsed = page.paragraph("");
      std::string expected;
      for (size_t bytes = 0, n = 0; bytes < 2048 - 60 + pad; ++n) {
        const std::string word = words[n % std::size(words)];
        parsed->addWord(word, EpdFontFamily::REGULAR);
        expected += word;
        bytes += word.size() + 1;
      }
      refuseWordStore = true;
      page.set(*parsed, width);
      refuseWordStore = false;
      ASSERT_EQ(letters(page.lines), letters(expected)) << width << " " << pad;
    }
  }
}

// A real font steps its letters in whole pixels, so a word is drawn a little wider or narrower
// than the font says. Here every letter is up to three eighths of a pixel off, in sixteenths.
int offBy(const uint32_t cp) { return static_cast<int>(cp * 7 % 13) - 6; }

struct DriftingPage : Page {
  DriftingPage() {
    renderer.trueAdvanceFP = [this](const uint32_t cp) { return renderer.glyphAdvance(cp) * 16 + offBy(cp); };
  }
  // Drawn width less true width, in sixteenths of a pixel.
  static int drift(const std::string& word) {
    int sum = 0;
    const auto* text = reinterpret_cast<const uint8_t*>(word.c_str());
    while (const uint32_t cp = utf8NextCodepoint(&text)) sum -= offBy(cp);
    return sum;
  }
};

// Where a word is drawn narrower than the font says, the next word stands nearer to its true end
// than the gap between them shows. Counted from there, no gap may round to less than the tightest
// one: 6 px at 15 pt.
TEST(EvenLines, NoGapIsTooNarrowByTheFontsOwnMeasure) {
  int squeezed = 0;
  int kept = 0;
  for (const char* text : PROSE) {
    for (int width = 300; width <= WIDTH; width += 4) {
      DriftingPage page;
      page.set(*page.paragraph(text), width);
      for (size_t i = 0; i < page.lines.size(); ++i) {
        const auto& line = page.lines[i];
        bool tight = false;
        int stiff = 0;
        for (size_t w = 1; w < line.x.size(); ++w) {
          const int gap = line.x[w] - line.x[w - 1] - line.width[w - 1];
          if (gap == 0) continue;  // the words touch
          const int drift = DriftingPage::drift(line.words[w - 1]);
          EXPECT_GE(gap, 6) << line.words[w - 1];
          EXPECT_GE(gap * 16 + drift, 6 * 16 - 4) << line.words[w - 1] << " at width " << width;
          tight = tight || gap == 6;
          stiff += gap == 7 && drift < -4;
        }
        squeezed += tight;
        if (tight) kept += stiff;
        if (i + 1 < page.lines.size()) {
          EXPECT_EQ(line.right(), width + hangOf(line.words.back())) << "line " << i << " at width " << width;
        }
      }
      EXPECT_EQ(letters(page.lines), letters(std::string(text)));
    }
  }
  // Both happen: lines that are squeezed, and gaps on them that keep their width.
  EXPECT_GT(squeezed, 50);
  EXPECT_GT(kept, 20);
}

// What a word's letters lose or gain stays inside the word. The gaps of a line are still as even
// as whole pixels allow.
TEST(EvenLines, GapsStayEvenWhenWordsDrift) {
  int lines = 0;
  for (const char* text : PROSE) {
    DriftingPage page;
    page.set(*page.paragraph(text));
    for (size_t i = 0; i + 1 < page.lines.size(); ++i) {
      const auto gaps = gapsOf(page.lines[i]);
      if (gaps.empty()) continue;
      const auto [low, high] = std::minmax_element(gaps.begin(), gaps.end());
      if (*low < 8) continue;  // a squeezed line keeps some gaps wider: see above
      EXPECT_LE(*high - *low, 1) << "line " << i;
      ++lines;
    }
  }
  EXPECT_GT(lines, 20);
}

// Lines that are not justified have the font's space everywhere.
TEST(EvenLines, RaggedLinesKeepThePlainSpaceWhenWordsDrift) {
  DriftingPage page;
  page.style.alignment = CssTextAlign::Left;
  page.set(*page.paragraph(PROSE[1]));
  ASSERT_GT(page.lines.size(), 3u);
  for (const auto& line : page.lines) {
    for (const int gap : gapsOf(line)) EXPECT_EQ(gap, 7);
  }
}

// At 15 pt the space is 7 px and a squeezed line takes one whole pixel from a gap, never more.
TEST(EvenLines, ASqueezedGapGivesUpOnePixel) {
  int six = 0;
  for (const char* text : PROSE) {
    for (int width = 300; width <= WIDTH; width += 4) {
      Page page;
      page.set(*page.paragraph(text), width);
      for (const auto& line : page.lines) {
        for (const int gap : gapsOf(line)) {
          EXPECT_GE(gap, 6);
          six += gap == 6;
        }
      }
    }
  }
  EXPECT_GT(six, 100);
}

// Text set against the right edge keeps CrossPoint's breaker, which takes each line as it comes. On Lamplight's
// page it adds no third hyphen in a row either.
TEST(EvenLines, TheOrdinaryBreakerAddsNoThirdHyphenInARow) {
  int hyphens = 0;
  for (const bool lamp : {true, false}) {
    lamplight::layoutOn = lamp;
    Hyphenator::setPreferredLanguage("en");
    int longest = 0;
    for (int width = 150; width <= WIDTH; width += 2) {
      for (const char* prose : PROSE) {
        Page page;
        page.style.alignment = CssTextAlign::Right;
        auto text = page.paragraph(prose);
        page.set(*text, width);
        int run = 0;
        for (const Line& line : page.lines) {
          // A word wider than the line is split wherever it must be.
          const bool counts = endsWithHyphen(line) && line.words.size() > 1;
          run = counts ? run + 1 : 0;
          hyphens += counts;
          longest = std::max(longest, run);
        }
        std::string all;
        for (const Line& line : page.lines) {
          for (const std::string& word : line.words) all += word;
        }
        std::string asked(prose);
        asked.erase(std::remove(asked.begin(), asked.end(), ' '), asked.end());
        all.erase(std::remove(all.begin(), all.end(), '-'), all.end());
        asked.erase(std::remove(asked.begin(), asked.end(), '-'), asked.end());
        EXPECT_EQ(all, asked) << width;
      }
    }
    if (lamp) {
      EXPECT_LE(longest, 2);
    } else {
      EXPECT_GT(longest, 2) << "CrossPoint's page is as it was";
    }
  }
  EXPECT_GT(hyphens, 500);
  lamplight::layoutOn = true;
  Hyphenator::setPreferredLanguage("en");
}

// The patterns for English are made for two letters before a hyphen. CrossPoint's page keeps three.
TEST(EvenLines, EnglishMayBreakAfterTwoLetters) {
  Hyphenator::setPreferredLanguage("en");
  const auto breaksAfterTwo = [](const std::string& word) {
    for (const auto& b : Hyphenator::breakOffsets(word, false)) {
      if (b.byteOffset == 2) return true;
    }
    return false;
  };
  EXPECT_TRUE(breaksAfterTwo("between"));
  EXPECT_TRUE(breaksAfterTwo("remember"));
  for (const char* word : {"between", "remember", "decided", "important"}) {
    for (const auto& b : Hyphenator::breakOffsets(word, false)) {
      EXPECT_GE(b.byteOffset, 2u) << word;
      EXPECT_LE(b.byteOffset + 3, strlen(word)) << word;
    }
  }
  lamplight::layoutOn = false;
  Hyphenator::setPreferredLanguage("en");  // the language is looked up when a book opens
  EXPECT_FALSE(breaksAfterTwo("between"));
  EXPECT_FALSE(breaksAfterTwo("remember"));
  lamplight::layoutOn = true;
  Hyphenator::setPreferredLanguage("en");
}

// Random words, widths, attachments and settings: nothing lost, nothing past the edge.
TEST(EvenLines, RandomParagraphsAreComplete) {
  std::mt19937 random(3);
  const auto upTo = [&](const int n) { return static_cast<int>(random() % n); };
  const char* const parts[] = {
      "established", "of",    "I",    "—",      "well-known",          "“Quite",     "so,”", "representative",     "a",
      "it’s",        "1,204", "(see", "below)", "extra\u00ADordinary", "co-operate", "…",    "characteristically."};
  for (int round = 0; round < 4000; ++round) {
    Page page;
    page.hyphenate = upTo(4) != 0;
    if (upTo(4) == 0) page.style.alignment = CssTextAlign::Left;
    auto parsed = page.paragraph("");
    std::string expected;
    for (int i = 0, n = 1 + upTo(120); i < n; ++i) {
      const std::string word = parts[random() % std::size(parts)];
      const bool attached = i > 0 && upTo(8) == 0;
      parsed->addWord(word, EpdFontFamily::REGULAR, false, attached);
      expected += word;
    }
    const int width = 200 + upTo(225);
    if (upTo(3) == 0) page.set(*parsed, width - upTo(80), 1 + upTo(3));
    if (!parsed->isEmpty()) page.set(*parsed, width);
    std::string got = letters(page.lines);
    std::string want = letters(expected);
    for (size_t at; (at = want.find("\u00AD")) != std::string::npos;) want.erase(at, 2);
    ASSERT_EQ(got, want) << "round " << round;
  }
}

namespace {

// Splits at spaces like the parser does, and counts the characters of the source.
std::unique_ptr<ParsedText> sourceParagraph(const Page& page, const std::string& text, const bool focus = false) {
  auto parsed = std::make_unique<ParsedText>(page.hyphenate, focus, page.style, 5);
  std::string word;
  uint32_t offset = 0;
  uint32_t start = 0;
  for (size_t i = 0; i <= text.size(); ++i) {
    if (i == text.size() || text[i] == ' ') {
      if (!word.empty()) parsed->addWord(word, EpdFontFamily::REGULAR, false, false, start);
      word.clear();
      ++offset;
      continue;
    }
    if (word.empty()) start = offset;
    word += text[i];
    if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) ++offset;
  }
  return parsed;
}

struct Token {
  std::string text;
  int line;
  int x;
  uint32_t start;
  uint32_t end;
};

std::vector<Token> tokensOf(const Page& page, ParsedText& text, const int width) {
  std::vector<Token> tokens;
  int line = 0;
  text.layoutAndExtractLines(
      page.renderer, 0, static_cast<uint16_t>(width), [&](std::unique_ptr<TextBlock> block, auto) {
        for (uint16_t i = 0; i < block->wordCount(); ++i) {
          const auto range = block->wordSourceRange(i);
          tokens.push_back({block->wordText(i), line, block->wordXpos(i), range.start, range.end});
        }
        ++line;
      });
  return tokens;
}

std::vector<uint32_t> codepoints(const std::string& text) {
  std::vector<uint32_t> out;
  for (const auto* p = reinterpret_cast<const unsigned char*>(text.c_str()); *p;) out.push_back(utf8NextCodepoint(&p));
  return out;
}

const char* const MARKS[] = {"\u200B", "\u200C", "\u200D", "\u200E", "\u200F", "\u202A", "\u202B", "\u202C", "\u202D",
                             "\u202E", "\u2060", "\u2066", "\u2067", "\u2068", "\u2069", "\uFE0E", "\uFEFF"};

std::string with(std::string text, const std::string& what, const std::string& by) {
  for (size_t at = 0; (at = text.find(what, at)) != std::string::npos; at += by.size())
    text.replace(at, what.size(), by);
  return text;
}

}  // namespace

// Novels from Standard Ebooks put a word joiner before each dash.
TEST(InvisibleCharacters, ThePageIsTheSameWithoutThem) {
  for (const char* mark : MARKS) {
    if (std::string(mark) == "\u200B") continue;  // lets a line end
    for (const bool focus : {false, true}) {
      for (int width = 300; width <= WIDTH; width += 31) {
        Page page;
        const std::string text = PROSE[1];
        auto plain = sourceParagraph(page, text, focus);
        auto marked = sourceParagraph(
            page, with(with(text, "—", mark + std::string("—")), "regulating", std::string("regulating") + mark),
            focus);
        const auto expected = tokensOf(page, *plain, width);
        const auto got = tokensOf(page, *marked, width);
        ASSERT_EQ(got.size(), expected.size()) << codepoints(mark)[0];
        for (size_t i = 0; i < got.size(); ++i) {
          EXPECT_EQ(got[i].text, expected[i].text);
          EXPECT_EQ(got[i].line, expected[i].line);
          EXPECT_EQ(got[i].x, expected[i].x);
        }
      }
    }
  }
}

// The unseen signs of mathematics, the selectors of a variant and tags have no shape either.
TEST(InvisibleCharacters, ThePageIsTheSameWithoutTheRarerOnes) {
  for (const char* mark : {"\u2061", "\u2062", "\u2063", "\u2064", "\uFE00", "\U000E0001", "\U000E0100"}) {
    for (const bool focus : {false, true}) {
      for (int width = 300; width <= WIDTH; width += 62) {
        Page page;
        const std::string text = PROSE[1];
        auto plain = sourceParagraph(page, text, focus);
        auto marked = sourceParagraph(
            page, with(with(text, "—", mark + std::string("—")), "regulating", std::string("regu") + mark + "lating"),
            focus);
        const auto expected = tokensOf(page, *plain, width);
        const auto got = tokensOf(page, *marked, width);
        ASSERT_EQ(got.size(), expected.size()) << codepoints(mark)[0];
        for (size_t i = 0; i < got.size(); ++i) {
          EXPECT_EQ(got[i].text, expected[i].text);
          EXPECT_EQ(got[i].line, expected[i].line);
          EXPECT_EQ(got[i].x, expected[i].x);
        }
      }
    }
  }
}

// Bookmarks, clippings and links count the characters of the source, seen or not.
TEST(InvisibleCharacters, TokensKeepTheirPlaceInTheSource) {
  std::mt19937 random(11);
  const char* const parts[] = {"well-",   "known",  "—",        " ", " ",    "night", "\u202F",
                               "e\u0301", "charac", "teristic", "…", "日本", "語"};
  for (int round = 0; round < 3000; ++round) {
    Page page;
    page.hyphenate = random() % 2;
    std::string text = "A";
    for (int i = 0, n = 1 + random() % 60; i < n; ++i) {
      text += random() % 3 == 0 ? MARKS[random() % std::size(MARKS)] : parts[random() % std::size(parts)];
    }
    const auto letters = codepoints(text);
    auto parsed = sourceParagraph(page, text, random() % 2);
    uint32_t end = 0;
    std::string seen;
    for (const Token& token : tokensOf(page, *parsed, 60 + static_cast<int>(random() % 365))) {
      if (token.text == " ") continue;  // stands for a space with a joiner
      ASSERT_LE(end, token.start) << text;
      ASSERT_LE(token.end, letters.size()) << text;
      // What the range names in the source is what the token shows.
      std::string named;
      for (uint32_t i = token.start; i < token.end; ++i) {
        if (!lamplight::drawsNothing(letters[i])) utf8AppendCodepoint(letters[i], named);
      }
      const std::string source = utf8ComposeNfc(named);
      std::string shown = token.text;
      if (source != shown && !shown.empty() && shown.back() == '-') shown.pop_back();  // a hyphen that was added
      ASSERT_EQ(source, shown) << text;
      ASSERT_FALSE(lamplight::drawsNothing(letters[token.start])) << text;
      // Clippings put a space wherever the source has something between two tokens.
      const auto isSpace = [](const uint32_t cp) { return cp == ' ' || cp == 0x202F; };
      ASSERT_EQ(token.start > end, std::any_of(letters.begin() + end, letters.begin() + token.start, isSpace)) << text;
      seen += named;
      end = token.end;
    }
    std::string visible;
    for (const uint32_t cp : letters) {
      if (cp != ' ' && !lamplight::drawsNothing(cp)) utf8AppendCodepoint(cp, visible);
    }
    ASSERT_EQ(seen, visible) << text;
  }
}

namespace {
// Every way a paragraph with this word can break, in lines that are wide enough for it; '|' marks the line ends inside
// the word.
std::set<std::string> waysToSet(const std::string& before, const std::string& word, const std::string& after,
                                const bool hyphenate = true) {
  std::set<std::string> ways;
  const int widest = Page().renderer.getTextAdvanceX(0, word.c_str(), EpdFontFamily::REGULAR) + 10;
  for (int width = widest; width <= 400; ++width) {
    Page page;
    page.hyphenate = hyphenate;
    page.style.alignment = CssTextAlign::Left;
    auto parsed = sourceParagraph(page, before + word + after);
    const uint32_t from = codepoints(before).size();
    const uint32_t to = from + codepoints(word).size();
    std::string way;
    int line = -1;
    for (const Token& token : tokensOf(page, *parsed, width)) {
      if (token.start < from || token.start >= to) continue;
      if (line >= 0 && token.line != line) way += '|';
      way += token.text;
      line = token.line;
    }
    ways.insert(way);
  }
  return ways;
}
}  // namespace

TEST(InvisibleCharacters, JoinersForbidABreakAndZeroWidthSpacesAllowOne) {
  using Ways = std::set<std::string>;
  EXPECT_EQ(waysToSet("so it ", "well-known", " was", false), (Ways{"well-known", "well-|known"}));
  for (const std::string joiner : {"\u2060", "\uFEFF"}) {
    EXPECT_EQ(waysToSet("so it ", "well-" + joiner + "known", " was", false), Ways{"well-known"});
    EXPECT_EQ(waysToSet("so it ", "well—" + joiner + "known", " was", false), Ways{"well—known"});
    EXPECT_EQ(waysToSet("so it ", "日" + joiner + "本", " was", false), Ways{"日本"});
    // Nor between letters, where hyphenation would end a line.
    const Ways plain = waysToSet("so it ", "lighthouse", " was");
    EXPECT_TRUE(plain.count("light-|house"));
    const Ways joined = waysToSet("so it ", "light" + joiner + "house", " was");
    EXPECT_TRUE(joined.count("lighthouse"));
    EXPECT_FALSE(joined.count("light-|house"));
    // After a space it holds the space.
    EXPECT_EQ(waysToSet("so ", "it " + joiner + "was", " there", false), Ways{"it was"});
  }
  EXPECT_EQ(waysToSet("so it ", "light\u200Bhouse", " was", false), (Ways{"lighthouse", "light|house"}));
  EXPECT_EQ(waysToSet("so it ", "light\u2060\u200Bhouse", " was", false), (Ways{"lighthouse", "light|house"}));
  EXPECT_EQ(waysToSet("so it ", "well\u2011known", " was", false), Ways{"well\u2011known"});
  EXPECT_FALSE(waysToSet("so it ", "well\u2011known", " was", true).count("well\u2011|known"));
  EXPECT_EQ(waysToSet("so it ", "10\u202F000", " was", false), Ways{"10\u202F000"});
  EXPECT_EQ(waysToSet("so it ", "well—\u202Fknown", " was", false), Ways{"well—\u202Fknown"});
}

// The parser hands over a word in parts where its style changes.
TEST(InvisibleCharacters, TheyWorkAcrossStyles) {
  const auto set = [](const std::vector<std::pair<std::string, bool>>& parts, const int width) {
    Page page;
    page.hyphenate = false;
    page.style.alignment = CssTextAlign::Left;
    auto parsed = page.paragraph("");
    for (const auto& [text, attached] : parts) parsed->addWord(text, EpdFontFamily::REGULAR, false, attached);
    page.set(*parsed, width);
    std::string lines;
    for (const Line& line : page.lines) {
      if (!lines.empty()) lines += '|';
      for (size_t i = 0; i < line.words.size(); ++i) {
        if (i > 0 && line.x[i] - line.x[i - 1] - line.width[i - 1] > 0) lines += ' ';
        lines += line.words[i];
      }
    }
    return lines;
  };
  const int fits = Page().renderer.getTextAdvanceX(0, "so it was well-", EpdFontFamily::REGULAR) + 10;
  EXPECT_EQ(set({{"so", false}, {"it", false}, {"was", false}, {"well-", false}, {"known", true}}, fits),
            "so it was well-|known");
  EXPECT_EQ(set({{"so", false}, {"it", false}, {"was", false}, {"well-\u2060", false}, {"known", true}}, fits),
            "so it was|well-known");
  EXPECT_EQ(
      set({{"so", false}, {"it", false}, {"was", false}, {"well-", false}, {"\u2060", true}, {"known", true}}, fits),
      "so it was|well-known");
  EXPECT_EQ(set({{"so", false}, {"it", false}, {"was", false}, {"well\u200B", false}, {"known", true}}, fits),
            "so it was well|known");
  // Nothing visible between two spaces: one space stays.
  EXPECT_EQ(set({{"so", false}, {"\u200B", false}, {"it", true}}, 400), "so it");
  EXPECT_EQ(set({{"so", false}, {"\u200B", false}, {"it", false}}, 400), "so it");
  EXPECT_EQ(set({{"\u200B", false}}, 400), "");
}
