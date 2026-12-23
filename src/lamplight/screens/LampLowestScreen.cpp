#include "LampLowestScreen.h"

#if LAMPLIGHT

#include <Epub/ParsedText.h>
#include <Epub/blocks/TextBlock.h>
#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <I18n.h>

#include <algorithm>
#include <memory>
#include <vector>

#include "SdCardFontSystem.h"
#include "lamplight/LampNight.h"
#include "lamplight/LampWords.h"
#include "lamplight/TitleLines.h"

using Align = LampPen::Align;
using lamplight::DIM_STEPS;

namespace {
constexpr int MIDDLE = 240;
constexpr int FIRST_BASELINE = 164;
constexpr LampRect METER{28, 508, 424, 46};
constexpr LampRect START_BUTTON{28, 640, 212, 64};
constexpr LampRect KEEP_BUTTON{240, 640, 212, 64};

using Paragraph = std::vector<std::unique_ptr<TextBlock>>;

// As the reader sets body text, but ragged right: only a book says in which language its words may
// be divided, and without that full lines this short have wide gaps.
Paragraph setParagraph(const GfxRenderer& renderer, const int fontId, const std::string_view text, const int width) {
  BlockStyle style;
  style.alignment = CssTextAlign::Left;
  ParsedText parsed(/*hyphenationEnabled=*/false, /*focusReadingEnabled=*/false, style);
  for (const std::string_view word : lamplight::wordsOf(text)) {
    parsed.addWord(std::string(word), EpdFontFamily::REGULAR);
  }
  parsed.suppressFirstLineIndent();
  Paragraph lines;
  parsed.layoutAndExtractLines(
      renderer, fontId, static_cast<uint16_t>(width),
      [&lines](std::unique_ptr<TextBlock> line, uint32_t) { lines.push_back(std::move(line)); });
  return lines;
}
}  // namespace

void LampLowestScreen::onEnter() {
  LAMP_NIGHT.preview(static_cast<uint8_t>(light));
  LampScreen::onEnter();
}

void LampLowestScreen::onExit() {
  LAMP_NIGHT.endPreview();
  LampScreen::onExit();
}

bool LampLowestScreen::handleHomeGesture() {
  if (!asked || gpio.wasHomeKeyLongPressed()) return false;
  finish();
  return true;
}

void LampLowestScreen::show(const int wanted, const Phase next) {
  {
    RenderLock lock;
    light = std::clamp<int>(wanted, 1, DIM_STEPS);
    phase = next;
  }
  LAMP_NIGHT.preview(static_cast<uint8_t>(light));
  risenAt = millis();
  requestUpdate();
}

void LampLowestScreen::loop() {
  LampScreen::loop();
  if (phase != Phase::Rising || millis() - risenAt < STEP_MS) return;
  show(light + 1, light + 1 < DIM_STEPS ? Phase::Rising : Phase::Stopped);
}

int LampLowestScreen::placeAt(const int x, const int y) const {
  if (START_BUTTON.contains(x, y)) return START;
  if (KEEP_BUTTON.contains(x, y)) return KEEP;
  return phase == Phase::Rising ? PAGE : NOWHERE;
}

void LampLowestScreen::open(const int place) {
  if (place == START) {
    show(1, Phase::Rising);
  } else if (place == PAGE) {
    show(light, Phase::Stopped);
  } else {
    LAMP_NIGHT.setFloor(static_cast<uint8_t>(light));
    finish();
  }
}

// The upper key means more light.
void LampLowestScreen::step(const int direction) { show(light - direction, Phase::Stopped); }

void LampLowestScreen::draw(LampPen& pen) {
  pen.text(lamptype::TITLE_HOME, MIDDLE, 86, tr(STR_LAMP_LOWEST_TITLE), Align::Center, WIDTH);
  pen.across(MIDDLE - 48, MIDDLE + 48, 112);

  // The size that is read, so that the test is honest. In large type only one paragraph has room:
  // what to do, and from Start on the one to read. A smaller size only when not even that one fits.
  constexpr int LAST_BASELINE = METER.y - 20;
  constexpr int GAP = 16;
  constexpr uint8_t SMALLEST = 12;
  const bool waiting = phase == Phase::Waiting;
  uint8_t points = sdFontSystem.pointSizeFor(LAMP_NIGHT.whiteOnBlack());
  int fontId = 0;
  int line = 0;
  std::vector<Paragraph> paragraphs(2);
  for (;; --points) {
    fontId = LAMP_FONTS.fontId(renderer, LampFonts::Face::Text, points);
    line = points * 34 / 15;
    paragraphs[0] = setParagraph(renderer, fontId, tr(STR_LAMP_LOWEST_1), WIDTH);
    paragraphs[1] = setParagraph(renderer, fontId, tr(STR_LAMP_LOWEST_2), WIDTH);
    const auto fits = [line](const size_t lines, const int gap) {
      return FIRST_BASELINE + (static_cast<int>(lines) - 1) * line + gap <= LAST_BASELINE;
    };
    if (fits(paragraphs[0].size() + paragraphs[1].size(), GAP)) break;
    if (!fits(paragraphs[waiting ? 0 : 1].size(), 0) && points > SMALLEST) continue;
    paragraphs.erase(paragraphs.begin() + (waiting ? 1 : 0));
    break;
  }
  int top = FIRST_BASELINE - renderer.getFontAscenderSize(fontId);
  for (const Paragraph& paragraph : paragraphs) {
    for (const auto& one : paragraph) {
      one->render(renderer, fontId, LEFT, top);
      top += line;
    }
    top += GAP;
  }

  pen.frame(METER);
  for (int i = 0; i < DIM_STEPS; ++i) {
    const int left = METER.x + METER.w * i / DIM_STEPS;
    const int right = METER.x + METER.w * (i + 1) / DIM_STEPS;
    if (i > 0) pen.down(left, METER.y, METER.bottom());
    if (i < light) pen.fill({left + 4, METER.y + 4, right - left - 7, METER.h - 8});
  }
  pen.text(lamptype::META, MIDDLE, 588,
           lamplight::placeText(phase == Phase::Stopped ? tr(STR_LAMP_LOWEST_STOPPED) : tr(STR_LAMP_LOWEST_STEP),
                                static_cast<size_t>(light), DIM_STEPS),
           Align::Center);

  pen.frame({LEFT, START_BUTTON.y, WIDTH, START_BUTTON.h});
  pen.fill(KEEP_BUTTON);
  constexpr int BASELINE = 681;
  pen.text(lamptype::BUTTON, START_BUTTON.x + START_BUTTON.w / 2, BASELINE,
           waiting ? tr(STR_LAMP_START) : tr(STR_LAMP_START_AGAIN), Align::Center, START_BUTTON.w - 16);
  pen.text(lamptype::BUTTON, KEEP_BUTTON.x + KEEP_BUTTON.w / 2, BASELINE, tr(STR_LAMP_KEEP_THIS), Align::Center,
           KEEP_BUTTON.w - 16, false);
  pen.text(lamptype::META, MIDDLE, 764, tr(STR_LAMP_CHANGE_LATER), Align::Center, WIDTH);
}

#endif
