#include "LampNight.h"

#if LAMPLIGHT

#include <HalFrontlight.h>
#include <HalStorage.h>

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

void LampNight::tick() {
  if (!active) return;
  if (Frontlight.takeRequest()) {
    state.setByHand(Frontlight.isOn(), stepFor(Frontlight.brightness()), Frontlight.warmth());
    fade.jump(state.output());
    changed();
  }
  const uint32_t now = millis();
  const lamplight::LightOutput out = fade.at(now);
  if (out != written) write(out);
  // No card writes during a fade: they would stall it.
  steady = fade.settle(now);
  if (steady && unsaved && now - changedAt >= SAVE_DELAY_MS) save();
}

bool LampNight::takeInkChange(const bool drawnAtNight) {
  if (!active || !steady || inkAsked || drawnAtNight == state.isNight) return false;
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
  const lamplight::Pwm pwm = pwmFor(out);
  Frontlight.writeRaw(pwm.hz, pwm.bits, pwm.cool, pwm.warm);
  written = out;
  // What the panel and menus show. At night that is the floor, so a slide starts from there.
  const lamplight::LightOutput& shown = fade.target();
  Frontlight.report(percentFor(shown.step ? shown.step : state.dayStep), shown.warmth, shown.step > 0);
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
  state.clamp();
  return true;
}

#endif
