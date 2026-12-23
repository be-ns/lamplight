#include "LampNight.h"

#if LAMPLIGHT

#include <HalFrontlight.h>
#include <HalStorage.h>

#include "CrossPointSettings.h"

using lamplight::percentFor;
using lamplight::stepFor;

void LampNight::begin(const bool restoreLight, const bool savedOn, const uint8_t savedBrightness,
                      const uint8_t savedWarmth) {
  if (!Frontlight.present()) return;
  state.setByHand(true, stepFor(savedBrightness), savedWarmth);
  state.lightOn = savedOn;
  // Only a damaged file fails to load while it exists. Keep it for a look, and start fresh.
  if (!loadFromFile() && Storage.exists(getFilePath())) {
    constexpr const char* BAD = "/.crosspoint/lamplight/light.json.bad";
    Storage.remove(BAD);
    Storage.rename(getFilePath(), BAD);
  }
  if (!restoreLight) {
    state.isNight = false;
    state.lightOn = false;
  }
  active = true;
  fade.jump(state.output());
  write(fade.target());
}

void LampNight::toggleNight() {
  if (!active) return;
  state.toggleNight();
  inkAsked = false;
  fade.start(state.output(), millis());
  changed();
}

void LampNight::setByHand(const lamplight::LightOutput& light) {
  if (!active) return;
  state.setByHand(light.step > 0, light.step, light.warmth);
  fade.jump(state.output());
  changed();
}

void LampNight::chooseForLater(const uint8_t percent, const uint8_t warmth) {
  if (!active) return;
  state.chooseForLater(stepFor(percent), warmth);
  changed();
}

namespace {
lamplight::WhiteOnBlack whiteChoice() { return {SETTINGS.screenInverted != 0, SETTINGS.whiteAtNight != 0}; }
}  // namespace

bool LampNight::whiteOnBlack() const { return whiteChoice().shown(nightInk()); }

void LampNight::toggleWhiteOnBlack() {
  lamplight::WhiteOnBlack choice = whiteChoice();
  choice.toggle(nightInk());
  SETTINGS.screenInverted = choice.always ? 1 : 0;
  SETTINGS.whiteAtNight = choice.atNight ? 1 : 0;
  SETTINGS.saveToFile();
}

void LampNight::preview(const uint8_t step) {
  if (!active) return;
  previewing = true;
  fade.jump({step, 100});
}

void LampNight::endPreview() {
  if (!active || !previewing) return;
  previewing = false;
  fade.start(state.output(), millis());
}

void LampNight::setFloor(const uint8_t step) {
  state.nightFloorStep = step;
  state.floorAsked = true;
  state.clamp();
  changed();
}

bool LampNight::takeFloorQuestion() {
  if (!active || !state.isNight || state.floorAsked) return false;
  state.floorAsked = true;
  changed();
  return true;
}

void LampNight::setSteady(const bool steady) {
  if (!active) return;
  state.steady = steady;
  write(fade.at(millis()));
  changed();
}

void LampNight::tick() {
  if (!active) return;
  if (Frontlight.takeRequest()) {
    const bool wasNight = state.isNight;
    state.setByHand(Frontlight.isOn(), stepFor(Frontlight.brightness()), Frontlight.warmth());
    if (state.isNight != wasNight) inkAsked = false;
    fade.jump(state.output());
    changed();
  }
  const uint32_t now = millis();
  lamplight::LightOutput out = fade.at(now);
  if (fade.running()) out = oneStepToward(out, written.step);
  if (out != written) write(out);
  // No card writes during a fade: they would stall it.
  steady = out == fade.target() && fade.settle(now);
  if (steady && unsaved && now - changedAt >= SAVE_DELAY_MS) save();
}

bool LampNight::takeInkChange(const bool drawnAtNight) {
  if (!active || !steady || inkAsked || drawnAtNight == nightInk()) return false;
  inkAsked = true;
  return true;
}

void LampNight::flush() {
  if (active && unsaved) save();
}

void LampNight::prepareForSleep() {
  if (!active) return;
  flush();
  write({0, state.warmth});
  active = false;
}

void LampNight::write(const lamplight::LightOutput& out) {
  const lamplight::Pwm pwm = pwmFor(out, state.steady);
  Frontlight.writeRaw(pwm.hz, pwm.bits, pwm.cool, pwm.warm);
  written = out;
  // What the panel and menus show. At night that is the floor, so a slide starts from there.
  const lamplight::LightOutput& shown = fade.target();
  // Off, it is the day light that a key turns on again.
  const lamplight::LightOutput day{state.dayStep, state.warmth};
  const lamplight::LightOutput& reported = shown.step > 0 ? shown : day;
  Frontlight.report(percentFor(reported.step), reported.warmth, shown.step > 0);
}

void LampNight::changed() {
  unsaved = true;
  changedAt = millis();
}

void LampNight::save() {
  Storage.mkdir("/.crosspoint/lamplight");
  // One try per change: a full or missing card must not be retried every loop pass.
  saveToFile();
  unsaved = false;
}

void LampNight::toJson(JsonDocument& doc) const {
  doc["version"] = 1;
  doc["light_on"] = state.lightOn;
  doc["day_step"] = state.dayStep;
  doc["warmth"] = state.warmth;
  doc["night_floor_step"] = state.nightFloorStep;
  doc["is_night"] = state.isNight;
  doc["return_state"] = state.returnLightOn ? "day" : "off";
  doc["steady"] = state.steady;
  doc["floor_asked"] = state.floorAsked;
}

bool LampNight::fromJson(JsonVariantConst doc) {
  if (!doc.is<JsonObjectConst>()) return false;
  const lamplight::LightState defaults;
  state.lightOn = doc["light_on"] | defaults.lightOn;
  state.dayStep = doc["day_step"] | defaults.dayStep;
  state.warmth = doc["warmth"] | defaults.warmth;
  state.nightFloorStep = doc["night_floor_step"] | defaults.nightFloorStep;
  state.isNight = doc["is_night"] | defaults.isNight;
  state.returnLightOn = strcmp(doc["return_state"] | "off", "day") == 0;
  state.steady = doc["steady"] | defaults.steady;
  state.floorAsked = doc["floor_asked"] | defaults.floorAsked;
  state.clamp();
  return true;
}

#endif
