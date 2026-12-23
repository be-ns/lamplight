#include "LampLightSheet.h"

#if LAMPLIGHT

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdlib>

#include "CrossPointSettings.h"
#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "lamplight/LampNight.h"

using Align = LampPen::Align;
using Button = MappedInputManager::Button;
using lamplight::LIGHT_STEPS;
using lamplight::LightOutput;

namespace {
constexpr int LEFT = 28;
constexpr int RIGHT = 452;
constexpr int WIDTH = RIGHT - LEFT;
constexpr int PAGE_WIDTH = 480;
constexpr int HEIGHT = 410;  // between two lines of the page below
constexpr LampRect NIGHT_BAR{28, 34, 424, 84};
constexpr int LIGHT_Y = 194;
constexpr int WARMTH_Y = 272;
constexpr int TOUCH_HEIGHT = 56;
constexpr int WARMTH_STEPS = 10;
constexpr LampRect INVERT{28, 302, 212, 64};
constexpr LampRect CLEAN{240, 302, 212, 64};
constexpr uint32_t REST_MS = 250;
constexpr int SLIDE_FROM = 10;  // along a track, a touch slides from here on
constexpr int SWIPE_FROM = 30;  // across it, it is on its way to close the sheet

// The nearest of `positions` + 1 places on the track.
int positionAt(const int x, const int positions) {
  return (std::clamp(x - LEFT, 0, WIDTH) * positions + WIDTH / 2) / WIDTH;
}
bool onTrack(const int y, const int trackY) { return y >= trackY - TOUCH_HEIGHT / 2 && y < trackY + TOUCH_HEIGHT / 2; }
}  // namespace

int LampLightSheet::originX() const { return (renderer.getScreenWidth() - PAGE_WIDTH) / 2; }

void LampLightSheet::onEnter() {
  Activity::onEnter();
  inkBelow = LAMP_NIGHT.nightInk();
  requestUpdate();
}

void LampLightSheet::onExit() {
  // CrossPoint's own screens, in safe mode, start from its settings.
  if (everMoved && !LAMP_NIGHT.isNight()) {
    SETTINGS.frontlightOn = LAMP_NIGHT.shown().step > 0 ? 1 : 0;
    SETTINGS.frontlightBrightness = lamplight::percentFor(LAMP_NIGHT.dayStep());
    SETTINGS.frontlightWarmth = LAMP_NIGHT.dayWarmth();
    SETTINGS.saveToFile();
  }
  // The page below is drawn next, and that clears the panel. Not sooner: the sheet would use it up.
  if (cleanPage) {
    renderer.promoteNextRefresh(HalDisplay::FULL_REFRESH);
  } else if (SETTINGS.cleanAfterNight && LAMP_NIGHT.nightInk() != inkBelow) {
    renderer.promoteNextRefresh(HalDisplay::HALF_REFRESH);
  }
  Activity::onExit();
}

void LampLightSheet::moveTo(const int x) {
  LightOutput light = LAMP_NIGHT.shown();
  const LightOutput before = light;
  if (touched == Track::Light) light.step = static_cast<uint8_t>(positionAt(x, LIGHT_STEPS));
  if (touched == Track::Warmth) light.warmth = static_cast<uint8_t>(positionAt(x, WARMTH_STEPS) * 100 / WARMTH_STEPS);
  if (light == before) return;
  LAMP_NIGHT.setByHand(light);
  moved = everMoved = true;
  movedAt = millis();
}

void LampLightSheet::step(const int direction) {
  LightOutput light = LAMP_NIGHT.shown();
  light.step = static_cast<uint8_t>(std::clamp(light.step + direction, 0, static_cast<int>(LIGHT_STEPS)));
  LAMP_NIGHT.setByHand(light);
  everMoved = true;
  requestUpdate();
}

void LampLightSheet::tap(const int x, const int y) {
  if (y >= HEIGHT) {
    finish();
    return;
  }
  if (NIGHT_BAR.contains(x, y)) {
    LAMP_NIGHT.toggleNight();
  } else if (INVERT.contains(x, y)) {
    LAMP_NIGHT.toggleWhiteOnBlack();
    RenderLock lock;
    clean = true;
  } else if (CLEAN.contains(x, y)) {
    cleanPage = true;
    haptic_feedback::touchAction();
    finish();
    return;
  } else {
    return;
  }
  haptic_feedback::touchAction();
  requestUpdate();
}

// A finger that goes along the track moves the light at once. One that only touches it moves the
// light when it lifts: until then it may still go up, to close the sheet. False when it does.
bool LampLightSheet::followTouch() {
  int x = 0;
  int y = 0;
  const bool held = mappedInput.isScreenTouchHeld(x, y);
  if (held) {
    const int along = std::abs(x - startX);
    const int across = std::abs(y - startY);
    if (!sliding && across >= SWIPE_FROM && across > along) {
      touched = Track::None;
      return false;
    }
    sliding = sliding || (along >= SLIDE_FROM && along >= across);
    lastX = x;
    if (sliding) moveTo(x - originX());
  } else {
    const bool closes = !sliding && mappedInput.wasSwipe() == MappedInputManager::SwipeDir::Up;
    if (!sliding && !closes) moveTo(lastX - originX());
    touched = Track::None;
    if (closes) return false;
  }
  if (moved && (!held || millis() - movedAt >= REST_MS)) {
    moved = false;
    requestUpdate();
  }
  return true;
}

void LampLightSheet::loop() {
  if (!shown.load(std::memory_order_acquire)) return;
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTouchPressed(x, y)) {
    touched = onTrack(y, LIGHT_Y) ? Track::Light : onTrack(y, WARMTH_Y) ? Track::Warmth : Track::None;
    sliding = false;
    startX = lastX = x;
    startY = y;
  }
  if (touched != Track::None && followTouch()) return;
  if (mappedInput.wasScreenTapped(x, y)) {
    tap(x - originX(), y);
  } else if (mappedInput.wasSwipe() == MappedInputManager::SwipeDir::Up || mappedInput.wasReleased(Button::Back)) {
    finish();
  } else if (mappedInput.wasReleased(Button::NavPrevious)) {  // the upper key
    step(1);
  } else if (mappedInput.wasReleased(Button::NavNext)) {
    step(-1);
  }
}

void LampLightSheet::drawTrack(LampPen& pen, const int labelBaseline, const int y, const char* name,
                               const std::string& value, const int position, const int positions) const {
  constexpr int TICKS = 11;
  pen.label(LEFT, labelBaseline, name);
  pen.text(lamptype::META, RIGHT, labelBaseline, value, Align::Right);
  pen.across(LEFT, RIGHT, y);
  for (int i = 0; i < TICKS; ++i) pen.down(LEFT + (WIDTH - 1) * i / (TICKS - 1), y - 5, y + 6);
  const int knob = LEFT + WIDTH * position / positions;
  if (position > 0) pen.across(LEFT, knob, y - 1, 3);
  pen.node(knob, y, 12, false);
  pen.node(knob, y, 9);
}

void LampLightSheet::render(RenderLock&&) {
  const LightOutput light = LAMP_NIGHT.shown();
  const bool night = LAMP_NIGHT.isNight();
  const int screenWidth = renderer.getScreenWidth();
  renderer.fillRect(0, 0, screenWidth, HEIGHT, false);
  renderer.fillRect(0, HEIGHT - 2, screenWidth, 2, true);
  LampPen pen(renderer, originX());

  if (night) {
    pen.frame(NIGHT_BAR, 2);
  } else {
    pen.fill(NIGHT_BAR);
  }
  pen.ornament(lamplight::MOON_56, 70, NIGHT_BAR.y + NIGHT_BAR.h / 2, night);
  pen.text(lamptype::BUTTON, 112, 73, tr(STR_LAMP_NIGHT), Align::Left, 0, night);
  pen.text(lamptype::META, 112, 102, tr(STR_LAMP_NIGHT_DETAIL), Align::Left, 330, night);

  drawTrack(pen, 160, LIGHT_Y, tr(STR_LAMP_LIGHT),
            light.step == 0 ? tr(STR_LAMP_LIGHT_OFF) : std::to_string(light.step), light.step, LIGHT_STEPS);
  const int warmth = (light.warmth * WARMTH_STEPS + 50) / 100;
  drawTrack(pen, 238, WARMTH_Y, tr(STR_LAMP_WARMTH), std::to_string(warmth), warmth, WARMTH_STEPS);

  const bool inverted = LAMP_NIGHT.whiteOnBlack();
  pen.frame({LEFT, INVERT.y, WIDTH, INVERT.h});
  pen.down(CLEAN.x, CLEAN.y, CLEAN.bottom());
  if (inverted) pen.fill(INVERT);
  constexpr int BASELINE = 342;
  pen.text(lamptype::BUTTON_SMALL, INVERT.x + INVERT.w / 2, BASELINE, tr(STR_LAMP_INVERT), Align::Center, INVERT.w - 16,
           !inverted);
  pen.text(lamptype::BUTTON_SMALL, CLEAN.x + CLEAN.w / 2, BASELINE, tr(STR_LAMP_CLEAN), Align::Center, CLEAN.w - 16);
  pen.fill({214, 392, 52, 4});

  shown.store(true, std::memory_order_release);
  renderer.displayBuffer(clean ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  clean = false;
}

#endif
