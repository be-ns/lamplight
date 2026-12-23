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
  bool present() const { return active; }
  // Pages are drawn in the stronger night ink. Also while the lowest light is chosen.
  bool nightInk() const { return state.isNight || previewing; }
  // The page is white on black now. Not CrossPoint's switch alone: there is one for the night too.
  bool whiteOnBlack() const;
  void toggleWhiteOnBlack();

  // What the light sheet shows and changes. A change by hand always means day.
  lamplight::LightOutput shown() const { return state.output(); }
  uint8_t dayStep() const { return state.dayStep; }
  // The chosen one: the light can still have Night's color.
  uint8_t dayWarmth() const { return state.warmth; }
  void setByHand(const lamplight::LightOutput& light);
  // The level the light comes on with, chosen while it is off (the web settings page).
  void chooseForLater(uint8_t percent, uint8_t warmth);

  // "Your lowest light": shows a step without choosing it, until `endPreview`.
  void preview(uint8_t step);
  void endPreview();
  uint8_t floorStep() const { return state.nightFloorStep; }
  void setFloor(uint8_t step);
  // True once, the first time Night is on. The reader may then choose the lowest light.
  bool takeFloorQuestion();

  bool isSteady() const { return state.steady; }
  void setSteady(bool steady);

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
  bool previewing = false;
  uint32_t changedAt = 0;
};

#define LAMP_NIGHT LampNight::getInstance()

#endif
