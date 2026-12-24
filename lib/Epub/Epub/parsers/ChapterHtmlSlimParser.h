#pragma once

#include <HalStorage.h>
#include <expat.h>

#include <array>
#include <climits>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "Epub/FootnoteEntry.h"
#include "Epub/LampNotes.h"
#include "Epub/ParsedText.h"
#include "Epub/ReaderRenderSpec.h"
#include "Epub/VisibleTextUtils.h"
#include "Epub/blocks/ImageBlock.h"
#include "Epub/blocks/TextBlock.h"
#include "Epub/css/CssParser.h"
#include "Epub/css/CssStyle.h"

class Page;
class PageElement;
class PageLine;
class GfxRenderer;
class Epub;

#define MAX_WORD_SIZE 200

class ChapterHtmlSlimParser {
  std::shared_ptr<Epub> epub;
  const std::string& filepath;
  GfxRenderer& renderer;
  std::function<void(std::unique_ptr<Page>, uint16_t, uint16_t, uint32_t)> completePageFn;
  std::function<void()> popupFn;  // Popup callback
  bool imagePopupFired = false;   // popupFn fired for the first image probe (single-shot)
  int depth = 0;
  int skipUntilDepth = INT_MAX;
  int boldUntilDepth = INT_MAX;
#if LAMPLIGHT
  int captionUntilDepth = INT_MAX;
#endif
  int italicUntilDepth = INT_MAX;
  // Depth of the open h1-h6, INT_MAX outside one. Blocks started inside it are not
  // hyphenated: a title split across lines mid-word reads badly.
  int headingDepth = INT_MAX;
  bool blockHyphenationEnabled() const { return hyphenationEnabled && headingDepth == INT_MAX; }
  // buffer for building up words from characters, will auto break if longer than this
  // leave one char at end for null pointer
  char partWordBuffer[MAX_WORD_SIZE + 1] = {};
  int partWordBufferIndex = 0;
  bool nextWordContinues = false;  // true when next flushed word attaches to previous (inline element boundary)
  std::unique_ptr<ParsedText> currentTextBlock = nullptr;
  // Ruby text state
  bool inRuby = false;
  int rubyStartWordIndex = -1;
  bool collectingRubyText = false;
  std::string rubyTextBuffer;
  std::unique_ptr<Page> currentPage = nullptr;
  int16_t currentPageNextY = 0;
  int fontId;
  float lineCompression;
  bool extraParagraphSpacing;
  uint8_t paragraphIndentSpaces = 2;
  int8_t characterSpacing = 0;
  uint8_t wordSpacingPercent = 100;
  PublisherFonts publisherFonts = PublisherFonts::Off;
  uint8_t paragraphAlignment;
  uint16_t viewportWidth;
  uint16_t viewportHeight;
  bool hyphenationEnabled;
  bool focusReadingEnabled;
  const CssParser* cssParser;
  bool embeddedStyle;
  uint8_t imageRendering;
  std::string contentBase;
  std::string imageBasePath;
  int imageCounter = 0;

  // Style tracking (replaces depth-based approach)
  struct StyleStackEntry {
    int depth = 0;
    bool hasBold = false, bold = false;
    bool hasItalic = false, italic = false;
    bool hasTextDecoration = false;
    CssTextDecoration textDecoration = CssTextDecoration::None;
    bool hasDirection = false;
    CssTextDirection direction = CssTextDirection::Ltr;
    bool setsParagraphDirection = false;
    bool hasTextAlign = false;
    CssTextAlign textAlign = CssTextAlign::Left;
    bool hasSup = false, sup = false;
    bool hasSub = false, sub = false;
    bool hasSmallCaps = false, smallCaps = false;
    bool hasTextTransform = false;
    CssTextTransform textTransform = CssTextTransform::None;
    bool hasWhiteSpace = false, preserveWhitespace = false;
    // Inline font size: a multiple of the parent size, or of the body size when rem.
    bool hasFontScale = false, fontScaleRem = false;
    float fontScale = 1.0f;
    bool hasFontFamily = false;
    uint32_t fontFamily = 0;  // CssStyle::fontFamily
  };
  std::vector<StyleStackEntry> inlineStyleStack;
  std::vector<BlockStyle> blockStyleStack;  // accumulated block styles from open ancestor elements
  CssStyle currentCssStyle;
  // Open elements by depth, for descendant/child CSS selectors. Deeper elements
  // resolve without ancestors, so contextual rules simply don't match there.
  static constexpr size_t MAX_CSS_ANCESTORS = 16;
  std::array<CssAncestor, MAX_CSS_ANCESTORS> cssAncestors{};
  bool effectiveBold = false;
  bool effectiveItalic = false;
  CssTextDecoration effectiveTextDecoration = CssTextDecoration::None;
  bool effectiveDirectionDefined = false;
  CssTextDirection effectiveDirection = CssTextDirection::Ltr;
  bool effectiveTextAlignDefined = false;
  CssTextAlign effectiveTextAlign = CssTextAlign::Left;
  bool effectiveSup = false;
  bool effectiveSub = false;
  bool effectiveSmallCaps = false;
  CssTextTransform effectiveTextTransform = CssTextTransform::None;
  bool capitalizePending = false;  // text-transform: capitalize has not reached this word's first letter
  bool effectivePreserveWhitespace = false;
  // Embedded font-family for the next word after PublisherFonts filtering; 0 = reader font.
  uint32_t effectiveFontFamily = 0;
  // Root-declared or predominant prose family, kept in the reader font in Accents mode.
  uint32_t bodyFontFamily = 0;
  bool bodyFontDetected = false;
  bool detectBodyFont();
  bool pendingPageBreak = false;  // set when a page-break-after element closes

  // Initial letter captured from a ::first-letter block or a leading float/initial-letter span,
  // drawn as a PageDropCap when its block is laid out.
  static constexpr size_t MAX_DROP_CAP_BYTES = 12;
  struct DropCapState {
    char text[MAX_DROP_CAP_BYTES + 1] = {};
    uint8_t length = 0;
    uint8_t codepoints = 0;
    uint8_t lines = 0;        // text lines the letter spans
    uint32_t fontFamily = 0;  // the letter's own, 0 for the paragraph's
    bool bold = false;
    bool firstLetterPending = false;  // capture the current block's first letter
    int spanDepth = -1;               // capturing the text of the span at this depth
  } dropCap;

  // Open elements with a CSS border or background shade. Each emits a PageBorderBox around
  // its content on every page it spans.
  struct BoxScope {
    int depth = 0;
    int16_t left = 0;
    int16_t right = 0;
    int16_t padTop = 0;  // outer edge to content, border included
    int16_t padBottom = 0;
    CssBorderSide sides[4];  // top, right, bottom, left
    bool shaded = false;
    int16_t top = -1;  // content extent on the current page
    int16_t bottom = -1;
    bool continued = false;  // sliced onto an earlier page
#if LAMPLIGHT
    uint16_t firstElement = 0;  // of its content on this page
#endif
  };
  static constexpr size_t MAX_BOX_SCOPES = 8;

  // Page-break carry-over: a paragraph's orphan/widow lines and a heading kept with what
  // follows move to the next page instead of being left behind.
  static constexpr size_t MAX_CARRIED_LINES = 6;
#if LAMPLIGHT
  // Lines that a larger word pushed off the grid go back to it by this much each. Too little to see.
  static constexpr int GRID_NUDGE = 2;
#endif
  const ParsedText* layoutParagraph = nullptr;
  bool layoutParagraphHasDropCap = false;
  uint8_t paragraphLinesOnPage = 0;
  uint8_t keepWithNextLines = 0;                       // trailing heading lines on this page
  uint32_t recentLineOffsets[MAX_CARRIED_LINES] = {};  // visible offsets of this page's last lines, newest last
  uint8_t recentLineCount = 0;
#if LAMPLIGHT
  bool rubyInParagraph = false;
  int16_t lastLineBottom = 0;      // where the page's last text line ends, spacing included
  bool returnsToGrid = false;      // a larger word pushed the last line off the grid; the next ones go back to it
  uint8_t linesAbovePicture = 0;   // heading lines right above the page's last picture
  int narrowestJustifiedFont = 0;  // ParsedText::narrowestJustified() of the font measured last
  int narrowestJustified = 0;
  bool textInChapter = false;  // body text stands above, since the chapter began
  uint8_t dropCapSpan = 0;     // lines beside the drop cap of this paragraph, while the letter is on this page
  bool takesDropCap(size_t paragraphLines) const;
#endif
  size_t linesToCarry(size_t& paragraphLines) const;
  size_t keepWithNextCarry() const;
  bool canCarry(size_t carry, bool withDropCap = false) const;
  void breakPageCarryingLines(size_t carry, size_t paragraphLines, uint32_t visibleOffset,
                              std::unique_ptr<PageElement> picture = nullptr);
#if LAMPLIGHT
  bool pictureGoesAlong(size_t carry, int nextLineHeight) const;
  int paddingOfMovedBoxes(size_t remaining) const;
  void leaveMovedContent(size_t remaining, int movedTop);
#endif
  std::vector<BoxScope> boxScopes;
  static constexpr size_t MAX_GRID_TABLE_COLUMNS = 4;
  // ponytail: buffer at most 160 tokens / 2 KB per row; larger rows use stacked flow.
  static constexpr size_t MAX_GRID_TABLE_ROW_WORDS = 160;
  static constexpr size_t MAX_GRID_TABLE_ROW_BYTES = 2048;
  int tableDepth = 0;
  bool insideTableCell = false;
  bool tableRowStacked = false;
  bool tableRowRtl = false;
  uint16_t tableRowsSpannedRemaining = 0;
  size_t tableRowTextBytes = 0;
  std::vector<std::unique_ptr<ParsedText>> tableRowCells;
  std::array<std::vector<std::unique_ptr<TextBlock>>, MAX_GRID_TABLE_COLUMNS> tableCellLines;
  std::vector<uint32_t> tableLineVisibleOffsets;
  bool listItemBulletOnly = false;  // true when currentTextBlock has only the <li> bullet
  CssBorderSide tableBorder;        // grid lines for the current table; invisible when unbordered
  // Column widths planned from a pre-scan of the table's markup; 0 columns = equal widths.
  std::array<uint16_t, MAX_GRID_TABLE_COLUMNS> tableColumnWidths{};
  uint8_t tableColumnCount = 0;
  struct TableColumnMeasure {
    uint16_t minWidth[MAX_GRID_TABLE_COLUMNS] = {};   // longest word
    uint16_t prefWidth[MAX_GRID_TABLE_COLUMNS] = {};  // longest unwrapped line
    uint8_t columns = 0;
  };

  // A font-size span that opens a block and holds all of its text sizes the whole block,
  // e.g. <p><span class="big">Chapter One</span></p>. Text after the span cancels it.
  struct InlineSizeState {
    float scale = 1.0f;
    int depth = -1;  // outermost sizing span
    bool valid = false;
    bool open = false;
  } inlineSize;

  // Tracks the innermost open <ul>/<ol> so <li> knows whether to number itself,
  // bullet itself, or (list-style-type: none) emit no marker at all. Pushed on
  // <ul>/<ol> open, popped on close, so nested lists restart their own counter
  // without disturbing the parent list's.
  struct ListContext {
    bool ordered = false;    // true for <ol>, false for <ul>
    bool styleNone = false;  // true when list-style-type: none is set on this list
    int counter = 0;         // incremented before each direct <li>; used as its number when ordered
    int depth = 0;           // parser depth at open time; matches the depth seen in endElement
                             // for the same tag, so a hidden nested list's close can't pop
                             // an outer list's context
  };
  std::vector<ListContext> listStack;

  // Anchor-to-page mapping: tracks which page each HTML id attribute lands on. A deque grows in
  // small chunks, so a long chapter never needs one large free block (a vector doubling past 512
  // anchors needs ~28 KB contiguous, and a failed allocation aborts).
  int completedPageCount = 0;
  std::deque<std::pair<std::string, uint16_t>> anchorData;
  std::string pendingAnchorId;  // deferred until after previous text block is flushed
#if LAMPLIGHT
  std::vector<uint16_t> anchorElements;  // for the anchors on this page, how many elements stood before each
#endif
  std::vector<std::string> tocAnchors;  // the list of anchors that are TOC chapter boundaries
  uint16_t xpathParagraphIndex = 0;
  uint16_t xpathListItemIndex = 0;
  // Canonical reading-position counter: zero-based Unicode codepoints in visible
  // <body> text. Token offsets flow through line breaking so every completed page
  // records the first source character it renders.
  uint32_t visibleTextOffset = 0;
  uint32_t partWordVisibleOffset = 0;
  uint32_t currentPageVisibleOffset = 0;
  bool currentPageVisibleOffsetSet = false;
  bool htmlEnded_ = false;
  bool syntheticCharacterData = false;
  VisibleTextUtils::Scope visibleTextScope;

  // Footnote link tracking
  bool insideFootnoteLink = false;
  int footnoteLinkDepth = -1;
  uint8_t currentFootnoteLinkId = 0;
  FootnoteEntry currentFootnote = {};
  int currentFootnoteLinkTextLen = 0;
  std::vector<std::pair<int, FootnoteEntry>> pendingFootnotes;  // <wordIndex, entry>
  int wordsExtractedInBlock = 0;
  // Latched when a ParsedText could not be created (OOM). Together with
  // ParsedText::hadDroppedWords() this turns layout OOM into ParseStatus::Error
  // so the section build fails readably instead of emitting pages with holes.
  bool layoutOom = false;
  bool stopRequested = false;

  // Resumable parse state. The one-shot parseAndBuildPages() drives these
  // internally; the incremental section builder drives them across render ticks
  // so a large single chapter can yield between pages instead of blocking the UI
  // until the whole thing is laid out. parseFile_ and the expat parser stay alive
  // for the lifetime of the parse so it can be paused and resumed at buffer
  // boundaries.
  XML_Parser xmlParser_ = nullptr;
  HalFile parseFile_;
  uint32_t parseStartTime_ = 0;

  void updateEffectiveInlineStyle();
  void startNewTextBlock(const BlockStyle& blockStyle, bool paragraphEnd = true);
  void flushPendingAnchor();
  void recordPendingAnchor(size_t elementsBefore);
  void completeCurrentPage();
  void emitCurrentPage();
  void noteContent(int top, int bottom);
  int lastLineGlyphBottom() const;
#if LAMPLIGHT
  int smallLineShift(int lineFontId) const;
  void alignToLineGrid(int layoutFontId, int paddingTop);
  int onLineGrid(int y, int floor) const;
  int nextLineTop(const TextBlock& line, int y, const PageLine* above) const;
  int lineTopOnPage(const PageLine& line) const;
  const PageLine* lineAbove() const;
  int lineSpace(const TextBlock& line) const;
  bool keepsLineGrid(const TextBlock& line) const;
  bool opensSection(const char* name, const CssStyle& style) const;
  bool belowSectionHeading() const;

  // Notes at the foot of the page: LampPageNotes.cpp
  struct PageNote {
    lamplight::Note* note;
    int lineTop;  // of the line with its mark
    std::vector<std::unique_ptr<TextBlock>> lines;
  };
  lamplight::Notes* notes = nullptr;
  std::vector<PageNote> pageNotes;  // of this page
  uint16_t footHeight = 0;          // what they take from viewportHeight
  bool insideNoteMark = false;
  void keepRoomForNotes(const TextBlock& line, int contentHeight);
  bool isShownBelow(const char* href) const;
  void setFootHeight();
  void addNotesToPage();
  std::vector<PageNote> takeNotesFrom(int top);
  std::vector<std::unique_ptr<TextBlock>> layOutNote(const lamplight::Note& note);
  void leaveEmptyLine();
#endif
  void openBoxScope(BlockStyle& ownStyle, const CssStyle& cssStyle);
  void closeBoxScope();
  void emitBoxSegment(const BoxScope& box, bool closing);
  void armFirstLetterDropCap(const char* tagName, const std::string& classAttr, const char* idAttr);
  // Applies the element's ::first-line small caps to the block it starts.
  void applyFirstLineStyle(const char* tagName, const std::string& classAttr, const char* idAttr);
  bool captureDropCapCodepoint(const char* bytes, int length);
  void cancelDropCapToWord();
  void layoutCurrentBlock(bool includeLastLine);
  void layoutDropCapLines(int layoutFontId, uint16_t effectiveWidth,
                          const std::function<void(std::unique_ptr<TextBlock>, uint32_t)>& emitLine,
                          bool includeLastLine);
  static uint8_t dropCapLines(const CssStyle& style);
  bool measureTableColumns(HalFile& file, TableColumnMeasure& out) const;
  void planTableColumns(const TableColumnMeasure& measure);
  void applyPendingPageBreak();
  void pushBlockStyle(const BlockStyle& accumulated);
  void flushPartWordBuffer();
  void breakTextLine(const BlockStyle& style);
  void fallbackTableRowToStacked();
  void closeTableCell();
  void finishTableRow();
  void addTableRowSeparator();
  void setCurrentPageVisibleOffset(uint32_t offset);
  void makePages(bool includeLastLine = true, bool paragraphEnd = true);
  void applyBlockFontScale(BlockStyle& blockStyle, const CssStyle& cssStyle, const char* tagName) const;
  int fontIdForScale(float scale) const;
  // The embedded family's font at `scale` when the book provides it, else fontIdForScale.
  int fontIdFor(float scale, uint32_t family) const;
  int prepareBlockFont(ParsedText& text, float scale);
  static EpdFontFamily::Style fontStyleForTextDecoration(CssTextDecoration decoration);
  static void applyDirectionToEntry(StyleStackEntry& entry, const CssStyle& css);
  static void applyTextDecorationToEntry(StyleStackEntry& entry, const CssStyle& css);
  static void applyInlinePresentationToEntry(StyleStackEntry& entry, const CssStyle& css);
  static void applyVerticalAlignToEntry(StyleStackEntry& entry, const CssStyle& css);
  void pushBlockTextStyleEntry(const CssStyle& cssStyle);
  void pushDecorationStyleEntry(CssTextDecoration defaultDecoration, const CssStyle& cssStyle);
  void emitHorizontalRule(const BlockStyle& blockStyle);
  // XML callbacks
  static void XMLCALL startElement(void* userData, const XML_Char* name, const XML_Char** atts);
  static void XMLCALL characterData(void* userData, const XML_Char* s, int len);
  static void XMLCALL defaultHandlerExpand(void* userData, const XML_Char* s, int len);
  static void XMLCALL endElement(void* userData, const XML_Char* name);

 public:
  explicit ChapterHtmlSlimParser(
      std::shared_ptr<Epub> epub, const std::string& filepath, GfxRenderer& renderer, const int fontId,
      const float lineCompression, const bool extraParagraphSpacing, const uint8_t paragraphAlignment,
      const uint16_t viewportWidth, const uint16_t viewportHeight, const bool hyphenationEnabled,
      const bool focusReadingEnabled,
      const std::function<void(std::unique_ptr<Page>, uint16_t, uint16_t, uint32_t)>& completePageFn,
      const bool embeddedStyle, const std::string& contentBase, const std::string& imageBasePath,
      const uint8_t imageRendering = 0, std::vector<std::string> tocAnchors = {},
      const std::function<void()>& popupFn = nullptr, const CssParser* cssParser = nullptr)

      : epub(epub),
        filepath(filepath),
        renderer(renderer),
        fontId(fontId),
        lineCompression(lineCompression),
        extraParagraphSpacing(extraParagraphSpacing),
        paragraphAlignment(paragraphAlignment),
        viewportWidth(viewportWidth),
        viewportHeight(viewportHeight),
        hyphenationEnabled(hyphenationEnabled),
        focusReadingEnabled(focusReadingEnabled),
        completePageFn(completePageFn),
        popupFn(popupFn),
        cssParser(cssParser),
        embeddedStyle(embeddedStyle),
        imageRendering(imageRendering),
        contentBase(contentBase),
        imageBasePath(imageBasePath),
        tocAnchors(std::move(tocAnchors)) {}

  ~ChapterHtmlSlimParser();
  void setTextSpacing(const int8_t character, const uint8_t wordPercent) {
    characterSpacing = character;
    wordSpacingPercent = wordPercent;
  }
  void setParagraphIndentSpaces(const uint8_t spaces) { paragraphIndentSpaces = spaces; }
  void setPublisherFonts(const PublisherFonts mode) { publisherFonts = mode; }
#if LAMPLIGHT
  void setNotes(lamplight::Notes* chapterNotes) { notes = chapterNotes; }
#endif

  // One-shot parse: builds every page before returning (begin + step* + finish).
  bool parseAndBuildPages();

  // Resumable parse, for the incremental section builder. Drive as:
  //   if (!beginParse()) fail;
  //   loop: switch (parseStep()) { More: keep going / yield; Done: finishParse(); Error: abortParse(); }
  // Pages are emitted via completePageFn as they complete during parseStep(), so
  // the caller can stop once enough pages are built and resume on a later tick.
  enum class ParseStatus { More, Done, Error };
  bool beginParse();
  ParseStatus parseStep();
  bool finishParse();  // flush the trailing page and tear down; false on OOM/stop
  void abortParse();   // tear down without flushing (error / abandon)
  // Safe from completePageFn; cleanup waits until the active callback returns.
  void requestStop();

  void addLineToPage(std::unique_ptr<TextBlock> line, uint32_t visibleOffset);
  const std::deque<std::pair<std::string, uint16_t>>& getAnchors() const { return anchorData; }
  // What an anchor on a later page marks can still move to the page after it.
  int completedPages() const { return completedPageCount; }

  // Byte progress of the in-flight parse, used to estimate a still-building section's total page
  // count (a giant single-spine book never fully lays out, so its real count is unknown). Valid
  // between beginParse() and finishParse()/abortParse().
  size_t parseBytesConsumed() { return parseFile_ ? parseFile_.position() : 0; }
  size_t parseTotalBytes() { return parseFile_ ? parseFile_.size() : 0; }
};
