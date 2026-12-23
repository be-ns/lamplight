#pragma once

#include <FrontlightManager.h>

// Thin firmware HAL over the SDK frontlight manager. It is inert on boards
// without a frontlight, so callers do not need board-specific conditionals.
class HalFrontlight {
 public:
  static HalFrontlight& getInstance() { return instance; }

  void begin(uint8_t brightness, uint8_t warmth, bool on);

  bool present() const { return manager.present(); }
  bool hasColorTemperature() const { return manager.hasColorTemperature(); }

  void setBrightness(uint8_t percent);
  void setWarmth(uint8_t warmPercent);
  void setOn(bool on);

  uint8_t brightness() const { return lastBrightness; }
#if LAMPLIGHT
  uint8_t warmth() const { return lastWarmth; }
#else
  uint8_t warmth() const { return manager.colorTemperature(); }
#endif
  bool isOn() const { return lit; }

#if LAMPLIGHT
  // Drives both channels directly, for LampNight. After the first call the
  // setters above only record what was asked for; takeRequest() hands it over.
  bool writeRaw(uint32_t hz, uint8_t bits, uint16_t cool, uint16_t warm);
  bool takeRequest();
  void report(uint8_t brightness, uint8_t warmth, bool on);
#endif

 private:
  HalFrontlight() = default;

  FrontlightManager manager;
  // The SDK represents off as brightness 0. Keep the selected brightness so
  // toggling back on restores it.
  uint8_t lastBrightness = 60;
  bool lit = false;
#if LAMPLIGHT
  uint8_t lastWarmth = 50;
  bool rawOwned = false;
  bool requested = false;
  uint32_t rawHz = 0;
  uint8_t rawBits = 0;
#endif

  static HalFrontlight instance;
};

#define Frontlight HalFrontlight::getInstance()
