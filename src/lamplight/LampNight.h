#pragma once

#if LAMPLIGHT

#include <PersistableStore.h>

#include "LampLight.h"

// Owns the light: Night on the Home key, fades, and light.json. CrossPoint's
// panel, edge slides and menus still call Frontlight; tick() picks those
// changes up and makes them the day light.
// Not CrossPoint's "night mode", which inverts the page.
class LampNight : public PersistableStore<LampNight> {
 public:
  // After Frontlight.begin(). The light returns at once, never brighter than before.
  // Until light.json exists, CrossPoint's saved light is the day light.
  void begin(bool restoreLight, bool savedOn, uint8_t savedBrightness, uint8_t savedWarmth);
  void toggleNight();
  // Every main loop pass.
  void tick();
  // Dark now, and any pending change saved. The state stays for the next wake.
  void prepareForSleep();
  // Saves a pending change now, before a restart or before USB takes the card.
  void flush();
  bool isNight() const { return state.isNight; }
  // True once when the light has stopped moving and the page was last drawn in the
  // other ink. It then follows.
  bool takeInkChange(bool drawnAtNight);

  static const char* getFilePath() { return "/.crosspoint/lamplight/light.json"; }
  void toJson(JsonDocument& doc) const;
  bool fromJson(JsonVariantConst doc);

 private:
  friend class PersistableStore<LampNight>;
  LampNight() = default;
  ~LampNight() = default;

  static constexpr uint32_t SAVE_DELAY_MS = 1000;

  void write(const lamplight::LightOutput& out);
  void changed();
  void save();

  lamplight::LightState state;
  lamplight::LightFade fade;
  lamplight::LightOutput written;
  bool active = false;
  bool unsaved = false;
  bool steady = true;
  bool inkAsked = false;  // since the last change between day and night
  uint32_t changedAt = 0;
};

#define LAMP_NIGHT LampNight::getInstance()

#endif
