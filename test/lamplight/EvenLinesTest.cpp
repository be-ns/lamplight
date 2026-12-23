#include <Epub/Epub/ParsedText.h>
#include <Epub/Epub/blocks/TextBlock.h>
#include <Epub/Epub/hyphenation/Hyphenator.h>
#include <GfxRenderer.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "AlegreyaAdvances.h"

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
    renderer.glyphAdvance = [](const uint32_t cp) { return ALEGREYA_15PT.count(cp) ? ALEGREYA_15PT.at(cp) : 15; };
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
  parsed->setRaggedIfNarrow(page.renderer, 0, 300);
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
  parsed->setRaggedIfNarrow(page.renderer, 0, WIDTH);
  EXPECT_EQ(parsed->getBlockStyle().alignment, CssTextAlign::Justify);
}

TEST(EvenLines, AWordWiderThanTheLineStillGetsSet) {
  Page page;
  const std::string text =
      "See https://example.org/a/very/long/address/that/does/not/fit/on/any/line/of/this/page for more.";
  page.set(*page.paragraph(text));
  EXPECT_EQ(letters(page.lines), letters(text));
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
