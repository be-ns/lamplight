// What EpubReaderActivity does only with Lamplight: the sheet with the time that is left,
// Contents, Text and More. docs/lamplight/spec.md, "Reader".

#include "activities/reader/EpubReaderActivity.h"

#if LAMPLIGHT

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "CrossPointSettings.h"
#include "LampFonts.h"
#include "LampShelf.h"
#include "MappedInputManager.h"
#include "PageFrame.h"
#include "ReaderFontSizes.h"
#include "SdCardFontSystem.h"
#include "activities/ActivityManager.h"
#include "activities/reader/ReaderUtils.h"
#include "activities/settings/TextSettingsActivity.h"
#include "clippings/ClippingText.h"
#include "screens/LampPassagesScreen.h"
#include "screens/LampQrScreen.h"
#include "util/DictionaryRegistry.h"

using Button = MappedInputManager::Button;
using Event = LampReaderSheet::Event;
using lamplight::ChapterRef;

namespace {
// The sizes that suit the page. Settings has the others.
constexpr uint8_t SMALLEST = 12;
constexpr uint8_t LARGEST = 22;

// In the order of the reader's own list of text settings.
enum TextRow { TYPEFACE, SIZE, SPACING, ALIGNMENT, FOCUS, TEXT_ROWS };
constexpr StrId TEXT_NAMES[] = {StrId::STR_LAMP_TYPEFACE, StrId::STR_LAMP_TYPE_SIZE, StrId::STR_LAMP_LINE_SPACING,
                                StrId::STR_LAMP_ALIGNMENT, StrId::STR_LAMP_FOCUS_READING};

// A long note takes a page or two.
constexpr int PAGES_WITH_WAY_BACK = 2;

enum MoreRow { PASSAGES, DROP, PAGE_QR, MORE_ROWS };
constexpr StrId MORE_NAMES[] = {StrId::STR_LAMP_PASSAGES, StrId::STR_LAMP_DROP, StrId::STR_LAMP_PAGE_QR};

auto chaptersOf(const Epub& epub) {
  return [&epub](const size_t i) {
    const auto entry = epub.getTocItem(static_cast<int>(i));
    return ChapterRef{entry.spineIndex, entry.level};
  };
}
}  // namespace

bool EpubReaderActivity::sheetHasChapters() const { return folio.chapters(); }

// Row of the Text panel to text setting: the size has a track, when there is a choice.
int EpubReaderActivity::textRowAt(const int row) const { return sheetSizes.size() > 1 && row >= SIZE ? row + 1 : row; }

bool EpubReaderActivity::prepareSheet(const Overlay target) {
  RenderLock lock;
  settleOverlayRefresh();
  if (!sheet) sheet = makeUniqueNoThrow<LampReaderSheet>();
  if (!sheet) {
    LOG_ERR("READER", "OOM: sheet");
    return false;
  }
  const int height = renderer.getScreenHeight();
  const auto show = [&](const int count, const int from, const int steps = 0) {
    sheet->showPanel(height, focusedTool, count, from, steps);
  };
  switch (target) {
    case Overlay::Contents: {
      bool atItsStart = false;
      show(epub->getTocItemsCount(), std::max(0, chapterHere(atItsStart)));
      break;
    }
    case Overlay::Text:
      sheetSizes = readerFontPointSizes(&sdFontSystem.registry(), SETTINGS.sdFontFamilyName);
      std::erase_if(sheetSizes, [](const uint8_t size) { return size < SMALLEST || size > LARGEST; });
      if (overlayPopup.isActive()) {
        show(overlayPopup.optionCount(), overlayPopup.selected());
      } else {
        const int steps = std::max(0, static_cast<int>(sheetSizes.size()) - 1);
        show(steps > 0 ? TEXT_ROWS - 1 : TEXT_ROWS, 0, steps);
      }
      break;
    case Overlay::More:
      show(MORE_ROWS, 0);
      break;
    default:
      sheet->showToolbar(height, sheetHasChapters());
      break;
  }
  return true;
}

// From the render task or the main loop, under RenderLock.
void EpubReaderActivity::renderSheet() const {
  if (!epub || !section) return;
  LampReaderSheet::Content content;
  bool atItsStart = false;
  if (overlay == Overlay::Toolbar) {
    content.time = folio.timeLeft();
    if (sheetHasChapters()) {
      const int position = folio.along(LampReaderSheet::TRACK_LENGTH);
      content.position = position;
      content.joints = folio.joints(LampReaderSheet::TRACK_LENGTH);
      content.trackText = [this, position](const int place) {
        bool start = false;
        const int entry = place == position ? chapterHere(start) : tocEntryAt(place);
        return entry < 0 ? epub->getTitle() : epub->getTocItem(entry).title;
      };
    }
  } else if (overlay == Overlay::Contents) {
    const int here = chapterHere(atItsStart);
    content.heading = tr(STR_TOOL_CONTENTS);
    content.row = [this, here](const int i) {
      const auto item = epub->getTocItem(i);
      return LampReaderSheet::Row{item.title, "", std::max(0, item.level - 1), i == here};
    };
  } else if (overlay == Overlay::Text && overlayPopup.isActive()) {
    content.heading = overlayPopup.heading();
    content.row = [this](const int i) {
      return LampReaderSheet::Row{overlayPopup.optionLabel(i), "", 0, i == overlayPopup.selected()};
    };
  } else if (overlay == Overlay::Text) {
    const auto size =
        std::find(sheetSizes.begin(), sheetSizes.end(), snapToNearestPointSize(sheetSizes, SETTINGS.fontPointSize));
    content.heading = I18N.get(sheetSizes.size() > 1 ? StrId::STR_LAMP_TYPE_SIZE : StrId::STR_TOOL_TEXT);
    content.position = size == sheetSizes.end() ? 0 : static_cast<int>(size - sheetSizes.begin());
    content.trackText = [this](const int i) { return std::to_string(sheetSizes[static_cast<size_t>(i)]); };
    content.row = [this](const int i) {
      const int row = textRowAt(i);
      std::string value = textRowValue(row);
      if (row == TYPEFACE && strcmp(SETTINGS.sdFontFamilyName, LampFonts::DAY) == 0) value = tr(STR_LAMP_LAMPLIGHT);
      if (row == FOCUS) value = I18N.get(SETTINGS.focusReadingEnabled ? StrId::STR_STATE_ON : StrId::STR_STATE_OFF);
      return LampReaderSheet::Row{I18N.get(TEXT_NAMES[row]), value};
    };
  } else {
    content.heading = tr(STR_TOOL_MORE);
    content.row = [](const int i) { return LampReaderSheet::Row{I18N.get(MORE_NAMES[i]), ""}; };
  }
  // Its edge lies between two lines of the type that the page has at first. With another size
  // the line that it would cut through goes away.
  const int fontId = SETTINGS.getReaderFontId();
  const int baseline = PageFrame::of(renderer).top + renderer.getFontAscenderSize(fontId);
  const int below = SETTINGS.fontPointSize * 9 / 15;  // what letters reach under it
  const int end = lamplight::ReaderSheetLayout::underALine(
      sheet->top(), baseline + below, renderer.getLineHeight(fontId, SETTINGS.getReaderLineCompression()));
  renderer.fillRect(0, end, renderer.getScreenWidth(), sheet->top() - end, false);
  sheet->draw(renderer, content);
}

// The page as it was, and the sheet on it. For a sheet that may be lower than the one before.
void EpubReaderActivity::repaintSheet() {
  RenderLock lock;
  settleOverlayRefresh();
  if (!overlayPageStored) {
    requestUpdate();
    return;
  }
  renderer.restoreBwBuffer(/*resyncPanelBaseline=*/false);
  overlayPageStored = renderer.storeBwBuffer();
  renderSheet();
  pushOverlayRefresh();
}

void EpubReaderActivity::handleSheetInput() {
  const auto touch = sheet->touch(mappedInput, renderer.getScreenWidth());
  switch (touch.event) {
    case Event::Close:
      closeOverlayToPage();
      return;
    case Event::Tile: {
      constexpr Overlay PANELS[] = {Overlay::Contents, Overlay::Text, Overlay::More};
      const bool back = overlay == PANELS[touch.value];
      focusedTool = touch.value;
      overlayPopup.dismiss();
      openOverlay(back ? Overlay::Toolbar : PANELS[touch.value]);
      return;
    }
    case Event::Previous:
    case Event::Next:
      stepChapter(touch.event == Event::Next ? 1 : -1);
      return;
    case Event::Track:
      if (overlay == Overlay::Toolbar) {
        goToTocEntry(tocEntryAt(touch.value));
      } else if (sheetSizes[static_cast<size_t>(touch.value)] != SETTINGS.fontPointSize) {
        SETTINGS.fontPointSize = sheetSizes[static_cast<size_t>(touch.value)];
        applyTextSettingLive();
      } else {
        repaintSheet();
      }
      return;
    case Event::Row:
      activateSheetRow(touch.value);
      return;
    case Event::Redraw:
      repaintSheet();
      return;
    case Event::None:
      break;
  }

  const bool up = mappedInput.wasReleased(Button::NavPrevious);
  if (!up && !mappedInput.wasReleased(Button::NavNext)) return;
  if (overlay == Overlay::Text && !overlayPopup.isActive() && sheetSizes.size() > 1) {
    // The upper key makes the text larger, as it makes the light brighter.
    const uint8_t now = snapToNearestPointSize(sheetSizes, SETTINGS.fontPointSize);
    const auto at = std::find(sheetSizes.begin(), sheetSizes.end(), now);
    if (up ? at + 1 == sheetSizes.end() : at == sheetSizes.begin()) return;
    SETTINGS.fontPointSize = up ? at[1] : at[-1];
    applyTextSettingLive();
  } else if (overlay != Overlay::Toolbar) {
    bool turned = false;
    {
      RenderLock lock;
      turned = sheet->turnList(up ? -1 : 1);
    }
    if (turned) repaintSheet();
  } else if (sheetHasChapters()) {
    stepChapter(up ? -1 : 1);
  } else {
    // The reader wants to go on: the sheet goes away with the page.
    {
      RenderLock lock;
      settleOverlayRefresh();
      overlay = Overlay::None;
      sheet.reset();
    }
    discardOverlayPage();
    notePageTurn(!up, pageTurn(!up));
    requestUpdate();
  }
}

void EpubReaderActivity::activateSheetRow(const int row) {
  const auto leave = [this] {
    RenderLock lock;
    settleOverlayRefresh();
    overlay = Overlay::None;
    sheet.reset();
    discardOverlayPage();
  };
  if (overlay == Overlay::Contents) {
    leave();
    goToTocEntry(row);
    return;
  }
  if (overlay == Overlay::Text) {
    if (overlayPopup.isActive()) {
      overlayPopup.choose(row);  // lays the page out again, unless the same was chosen
      prepareSheet(Overlay::Text);
      if (section) repaintSheet();
      return;
    }
    const int setting = textRowAt(row);
    if (setting == TYPEFACE) {
      leave();
      auto screen = makeUniqueNoThrow<TextSettingsActivity>(renderer, mappedInput, &sdFontSystem.registry(),
                                                            TextSettingsActivity::Tab::Family);
      if (!screen) {
        LOG_ERR("LAMP", "OOM: typefaces");
        requestUpdate();
        return;
      }
      startActivityForResult(std::move(screen), [this](const ActivityResult&) {
        applyReaderTextSettings();
        focusedTool = 1;
        overlay = prepareSheet(Overlay::Text) ? Overlay::Text : Overlay::None;
        requestUpdate();
      });
    } else if (setting == FOCUS) {
      SETTINGS.focusReadingEnabled = SETTINGS.focusReadingEnabled ? 0 : 1;
      applyTextSettingLive();
    } else {
      showTextRowPopup(setting);
    }
    return;
  }
  leave();
  switch (row) {
    case PASSAGES:
      openClippings();
      return;
    case DROP:
      // No question before it: opening the piece again brings it back.
      dropOnExit = true;
      onGoHome();
      return;
    case PAGE_QR: {
      std::string text = pageText();
      auto screen = text.empty() ? nullptr
                                 : makeUniqueNoThrow<LampQrScreen>(renderer, mappedInput, std::move(text),
                                                                   epub->getTitle(), LampQrScreen::PAGE_BYTES);
      if (!screen) {
        requestUpdate();
        return;
      }
      startActivityForResult(std::move(screen), [this](const ActivityResult&) { requestUpdate(); });
      return;
    }
    default:
      return;
  }
}

void EpubReaderActivity::openPassages() {
  auto screen =
      makeUniqueNoThrow<LampPassagesScreen>(renderer, mappedInput, epub->getTitle(), !cachedBookmarks.empty());
  if (!screen) {
    LOG_ERR("READER", "OOM: passages");
    requestUpdate();
    return;
  }
  startActivityForResult(std::move(screen), [this](const ActivityResult& result) {
    if (PRERENDER_BUILT) {
      RenderLock lock;
      pagePrerender.valid = false;  // a passage may be gone from the page
    }
    if (std::holds_alternative<MenuResult>(result.data)) {
      onReaderMenuConfirm(EpubReaderMenuActivity::MenuAction::BOOKMARKS);
      return;
    }
    if (const auto* place = std::get_if<ProgressChangeResult>(&result.data)) applyProgressChange(*place);
    requestUpdate();
  });
}

// The words of the page as the book has them: whole words, one paragraph to a line.
std::string EpubReaderActivity::pageText() const {
  const auto page = section ? section->loadPage(section->currentPage) : nullptr;
  if (!page) return "";
  struct Word {
    TextBlock::SourceRange at;
    const TextBlock* block;
    uint16_t index;
  };
  std::vector<Word> words;
  for (const auto& element : page->elements) {
    if (element->getTag() != TAG_PageLine) continue;
    const auto& block = static_cast<const PageLine&>(*element).getBlock();
    if (!block || !block->valid()) continue;
    for (uint16_t i = 0; i < block->wordCount(); ++i) words.push_back({block->wordSourceRange(i), block, i});
  }
  // A line that runs from right to left has its last word first.
  std::stable_sort(words.begin(), words.end(), [](const Word& a, const Word& b) { return a.at.start < b.at.start; });
  std::string text;
  uint32_t end = 0;
  bool paragraph = false;
  for (const Word& word : words) {
    paragraph |= word.block->wordStartsParagraph(word.index);
    const char* letters = word.block->wordText(word.index);
    if (!clippingText::hasVisibleText(letters)) continue;
    if (clippingText::hasEmSpacePrefix(letters)) letters += 3;
    const char between = paragraph ? '\n' : word.at.start > end || end == UINT32_MAX ? ' ' : '\0';
    clippingText::append(text, letters, between, SIZE_MAX, word.block->wordHasDiscretionaryHyphen(word.index));
    paragraph = false;
    end = word.at.end;
  }
  return text;
}

// For the render task: some words over the foot of the page, for a moment.
void EpubReaderActivity::sayOverPage(const char* message) {
  LampPen(renderer, (renderer.getScreenWidth() - 480) / 2).footNote(message);
  const ReaderUtils::ReaderRefreshScope readerRefresh;
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

// For the render task, after the place was saved or was not. The card did not take a save: said once,
// until its time is over or the page is turned. It waits while something else is said or a sheet is open.
void EpubReaderActivity::sayIfNotSaved(const bool room) {
  saveNotice.look();
  const uint32_t page = static_cast<uint32_t>(currentSpineIndex) << 16 | static_cast<uint16_t>(section->currentPage);
  // Who turns the page has seen the words at its foot. They do not follow to every page.
  if (saveNotice.showing() && page != saveNoticePage) saveNotice.seen();
  if (!saveNotice.draws(room, millis())) return;
  sayOverPage(tr(STR_LAMP_NOT_SAVED));
  saveNotice.shown(millis());
  saveNoticePage = page;
}

// For the render task: a message about a passage is on the glass, and its time starts now.
// A card that is full answers slowly, and the message would be over before anyone saw it.
void EpubReaderActivity::clippingMessageShown() {
  if (clippingMessageTime != clippingMessageSeen) clippingMessageSeen = clippingMessageTime = millis();
}

// Until one is chosen in Settings, the first dictionary on the card is the reader's.
bool EpubReaderActivity::hasDictionary() {
  std::string path;
  if (DictionaryRegistry::resolveBasePath(SETTINGS.dictionaryName, path)) return true;
  std::vector<DictionaryEntry> found;
  DictionaryRegistry::discover(found);
  if (found.empty()) return false;
  strlcpy(SETTINGS.dictionaryName, found.front().name.c_str(), sizeof(SETTINGS.dictionaryName));
  SETTINGS.saveToFile();
  return true;
}

// Chapters

// The table of contents entry that the page is in, or -1 before the first one.
int EpubReaderActivity::chapterHere(bool& atItsStart) const {
  if (!section || epub->getTocItemsCount() == 0) return -1;
  const int entry = section->getTocIndexForPage(section->currentPage);
  if (entry < 0) return -1;
  const auto item = epub->getTocItem(entry);
  const int first = item.anchor.empty() ? 0 : section->findAnchor(item.anchor).value_or(0);
  atItsStart = item.spineIndex == currentSpineIndex && section->currentPage <= first;
  return entry;
}

// The chapter at a place on the track.
int EpubReaderActivity::tocEntryAt(const int place) const {
  const float part = static_cast<float>(place) / LampReaderSheet::TRACK_LENGTH;
  const int count = epub->getTocItemsCount();
  int spine = 0;
  for (int from = 0, until = epub->getSpineItemsCount() - 1; from < until; spine = from) {
    const int middle = (from + until) / 2;
    if (epub->calculateProgress(middle, 1.0f) > part) {
      until = middle;
    } else {
      from = middle + 1;
    }
  }
  const int first = epub->getTocIndexForSpineIndex(spine);
  if (first < 0) return count > 0 ? 0 : -1;
  // Several in one file: where each one starts is not known before it is laid out.
  int here = 1;
  while (first + here < count && epub->getTocItem(first + here).spineIndex == spine) ++here;
  const float start = epub->calculateProgress(spine, 0.0f);
  const float length = epub->calculateProgress(spine, 1.0f) - start;
  const int within = length > 0 ? static_cast<int>((part - start) / length * static_cast<float>(here)) : 0;
  return first + std::clamp(within, 0, here - 1);
}

void EpubReaderActivity::goToTocEntry(const int entry) {
  const auto item = entry >= 0 ? epub->getTocItem(entry) : BookMetadataCache::TocEntry{};
  if (entry >= 0 && item.spineIndex >= 0) {
    RenderLock lock;
    settleOverlayRefresh();
    clearDeferredReposition();
    currentSpineIndex = item.spineIndex;
    pendingAnchor = item.anchor;
    nextPageNumber = 0;
    section.reset();
    discardOverlayPage();
  }
  requestUpdate();
}

void EpubReaderActivity::stepChapter(const int direction) {
  const int count = epub->getTocItemsCount();
  const auto at = chaptersOf(*epub);
  bool atItsStart = false;
  int here = -1;
  {
    RenderLock lock;
    if (!section) return;
    here = chapterHere(atItsStart);
  }
  int target = here;
  if (direction > 0) {
    target = here < 0 ? 0
                      : static_cast<int>(lamplight::nextChapter(lamplight::chapterStart(static_cast<size_t>(here), at),
                                                                static_cast<size_t>(count), at));
    if (target >= count) return;
  } else {
    if (here < 0) return;
    const int start = static_cast<int>(lamplight::chapterStart(static_cast<size_t>(here), at));
    // From the middle of a chapter, first to where it starts.
    if (atItsStart && start == here) {
      if (start == 0) return;
      target = static_cast<int>(lamplight::chapterStart(static_cast<size_t>(start - 1), at));
    } else {
      target = start;
    }
  }
  goToTocEntry(target);
}

bool EpubReaderActivity::offersWayBack() const {
  if (!lamplight::layoutOn || footnoteDepth == 0 || linkTarget.spineIndex != currentSpineIndex) return false;
  const int page = section ? section->currentPage : nextPageNumber;
  return linkTarget.pageNumber < 0 || std::abs(page - linkTarget.pageNumber) <= PAGES_WITH_WAY_BACK;
}

// Who reads on from where a link led has no more use for the page it was on.
void EpubReaderActivity::forgetOldLinks() {
  if (lamplight::layoutOn && !offersWayBack()) footnoteDepth = 0;
}

bool EpubReaderActivity::wayBackTapped() const {
  int x = 0;
  int y = 0;
  if (!offersWayBack() || !mappedInput.wasScreenTapped(x, y)) return false;
  const int width = renderer.getScreenWidth();
  return y >= renderer.getScreenHeight() - PageFrame::RULE_FROM_BOTTOM - 12 && std::abs(x - width / 2) <= width / 4;
}

#endif
