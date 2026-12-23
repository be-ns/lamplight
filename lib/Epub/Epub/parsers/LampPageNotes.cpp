#if LAMPLIGHT

#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "ChapterHtmlSlimParser.h"
#include "Epub/Page.h"

// Notes at the foot of a page. When a line with a mark goes on the page, its note is laid out too. If the note
// fits below that line, the page gets as many lines less at its end, so everything after it runs on to the next
// page as it does at any page end. If it doesn't fit, the page stays as it is and the mark is a link to the note.
// All of this happens while the pages are made, so no page changes when it is read.

namespace {
constexpr float NOTE_SCALE = 13.0f / 15.0f;
// At least this much is free between the baseline of the last line of text and the rule above the notes.
constexpr int LEAST_GAP = 20;

int noteStep(const int step) { return step * 28 / 34; }

// Whole lines of text that make room for these lines of notes and the rule above them.
int roomFor(const size_t lines, const int step) {
  return lines == 0 ? 0 : (static_cast<int>(lines) * noteStep(step) + LEAST_GAP + step - 1) / step * step;
}

size_t countLines(const auto& notes) {
  size_t count = 0;
  for (const auto& note : notes) count += note.lines.size();
  return count;
}
}  // namespace

bool ChapterHtmlSlimParser::isShownBelow(const char* href) const {
  return std::any_of(pageNotes.begin(), pageNotes.end(),
                     [href](const PageNote& one) { return one.note->href == href; });
}

void ChapterHtmlSlimParser::setFootHeight() {
  const int room = roomFor(countLines(pageNotes), renderer.getLineHeight(fontId, lineCompression));
  viewportHeight = static_cast<uint16_t>(viewportHeight + footHeight - room);
  footHeight = static_cast<uint16_t>(room);
}

// For a line that is about to go on this page at currentPageNextY.
void ChapterHtmlSlimParser::keepRoomForNotes(const TextBlock& line, const int contentHeight) {
  if (!notes || tableDepth > 0) return;
  const int step = renderer.getLineHeight(fontId, lineCompression);
  const int page = viewportHeight + footHeight;
  // The lines next to an initial letter can't go to the next page without it.
  const int below = layoutParagraphHasDropCap ? 3 * step : 0;
  for (const auto& link : line.getLinkSpans()) {
    lamplight::Note* const note = notes->find(link.href);
    if (!note || note->text.empty() || isShownBelow(link.href)) continue;
    auto lines = layOutNote(*note);
    const int room = roomFor(countLines(pageNotes) + lines.size(), step);
    if (lines.empty() || room > page / 2 || currentPageNextY + contentHeight + below + room > page) continue;
    note->shown = true;
    pageNotes.push_back({note, currentPageNextY, std::move(lines)});
    setFootHeight();
  }
}

std::vector<std::unique_ptr<TextBlock>> ChapterHtmlSlimParser::layOutNote(const lamplight::Note& note) {
  std::vector<std::unique_ptr<TextBlock>> lines;
  BlockStyle style;
  style.alignment = CssTextAlign::Left;
  style.textAlignDefined = true;
  style.textIndentDefined = true;
  std::unique_ptr<ParsedText> text;
  bool joined = false;  // the next word goes on without a space
  const auto addWords = [&](std::string_view word, const EpdFontFamily::Style runStyle) {
    // A no-break space holds the words around it together, as it does in the text.
    constexpr std::string_view NO_BREAK = "\u00A0", NARROW = "\u202F";
    while (!word.empty()) {
      const size_t end = std::min(word.find(NO_BREAK), word.find(NARROW));
      if (end != 0) text->addWord(std::string(word.substr(0, end)), runStyle, false, joined, 0);
      joined = true;
      if (end == std::string_view::npos) return;
      text->addWord(" ", runStyle, false, true, 0);
      word.remove_prefix(end + (word.substr(end).starts_with(NO_BREAK) ? NO_BREAK.size() : NARROW.size()));
    }
  };
  const auto layOut = [&] {
    if (!text) return;
    const int font = prepareBlockFont(*text, NOTE_SCALE);
    text->layoutAndExtractLines(
        renderer, font, viewportWidth,
        [&lines](std::unique_ptr<TextBlock> line, uint32_t) { lines.push_back(std::move(line)); }, true,
        characterSpacing, wordSpacingPercent, SIZE_MAX, &stopRequested);
    layoutOom = layoutOom || text->hadDroppedWords();
  };
  lamplight::forEachRun(note.text, [&](std::string_view run, const EpdFontFamily::Style runStyle, const bool newLine) {
    if (newLine) {
      const bool first = !text;
      layOut();
      text = makeUniqueNoThrow<ParsedText>(hyphenationEnabled, false, style, paragraphIndentSpaces);
      if (!text) return;
      if (first) text->addWord(note.mark, markStyle(note), false, false, 0);
      joined = false;
    }
    if (!text) return;
    while (!run.empty()) {
      const std::string_view word = run.substr(0, run.find(' '));
      addWords(word, runStyle);
      run.remove_prefix(word.size());
      if (run.empty()) return;
      run.remove_prefix(1);
      joined = false;
    }
  });
  layOut();
  return lines;
}

// The notes of the lines from here on, which go to the next page.
std::vector<ChapterHtmlSlimParser::PageNote> ChapterHtmlSlimParser::takeNotesFrom(const int top) {
  std::vector<PageNote> along;
  const auto first = std::stable_partition(pageNotes.begin(), pageNotes.end(),
                                           [top](const PageNote& one) { return one.lineTop < top; });
  for (auto it = first; it != pageNotes.end(); ++it) {
    it->lineTop -= top;
    along.push_back(std::move(*it));
  }
  pageNotes.erase(first, pageNotes.end());
  return along;
}

// The last line of the notes stands where the last line of a full page of text would be.
void ChapterHtmlSlimParser::addNotesToPage() {
  if (pageNotes.empty()) {
    setFootHeight();
    return;
  }
  const int step = std::max(1, renderer.getLineHeight(fontId, lineCompression));
  const int page = viewportHeight + footHeight;
  const int lastTop = std::max(0, page - std::max(step, renderer.getLineHeight(fontId))) / step * step;
  int baseline =
      lastTop + renderer.getFontAscenderSize(fontId) - noteStep(step) * (static_cast<int>(countLines(pageNotes)) - 1);
  bool first = true;
  for (PageNote& one : pageNotes) {
    if (one.note->aside) anchorData.push_back({one.note->anchor, static_cast<uint16_t>(completedPageCount)});
    for (auto& block : one.lines) {
      const int top = baseline - block->lineAscent(renderer, fontId);
      if (first) block->setRuleAbove();
      first = false;
      auto line = makeUniqueNoThrow<PageLine>(std::move(block), 0, static_cast<int16_t>(top));
      if (!line) {
        LOG_ERR("EHP", "OOM: PageLine of a note");
        layoutOom = true;
        return;
      }
      line->setNote();
      currentPage->elements.push_back(std::move(line));
      baseline += noteStep(step);
    }
  }
  pageNotes.clear();
  setFootHeight();
}

#endif
