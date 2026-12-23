#include "HalFrontlight.h"

#include <Logging.h>

HalFrontlight HalFrontlight::instance;

void HalFrontlight::begin(const uint8_t brightness, const uint8_t warmth, const bool on) {
  // begin() runs the hardware probe (EEGO A4: an I2C ACK from the LM3630A at
  // 0x36) that decides present(), so it must come FIRST. Guarding on present()
  // before begin() would skip the probe forever and hide the light on units
  // that actually have one. begin() is inert on boards without a frontlight.
  manager.begin();
  if (!manager.present()) return;

  lastBrightness = brightness > 100 ? 100 : brightness;
  lit = on;
#if LAMPLIGHT
  lastWarmth = warmth > 100 ? 100 : warmth;
#endif
  // Brightness first: warmth applied at brightness 0 is an off write, which
  // puts the Picco LED driver in standby right before the on write.
  manager.setBrightness(lit ? lastBrightness : 0);
  manager.setColorTemperature(warmth > 100 ? 100 : warmth);
  LOG_INF("LIGHT", "Frontlight up: %u%% warm=%u%% %s", lastBrightness, manager.colorTemperature(), lit ? "on" : "off");
}

void HalFrontlight::setBrightness(const uint8_t percent) {
  lastBrightness = percent > 100 ? 100 : percent;
#if LAMPLIGHT
  requested = true;
  if (rawOwned) return;
#endif
  if (lit) manager.setBrightness(lastBrightness);
}

void HalFrontlight::setWarmth(const uint8_t warmPercent) {
#if LAMPLIGHT
  lastWarmth = warmPercent > 100 ? 100 : warmPercent;
  requested = true;
  if (rawOwned) return;
#endif
  manager.setColorTemperature(warmPercent > 100 ? 100 : warmPercent);
}

void HalFrontlight::setOn(const bool on) {
  if (on == lit) return;
  lit = on;
#if LAMPLIGHT
  requested = true;
  if (rawOwned) return;
#endif
  manager.setBrightness(lit ? lastBrightness : 0);
}

#if LAMPLIGHT
bool HalFrontlight::writeRaw(const uint32_t hz, const uint8_t bits, const uint16_t cool, const uint16_t warm) {
  const auto& fl = BoardConfig::ACTIVE.frontlight;
  if (!manager.present() || !manager.hasColorTemperature()) return false;
  const uint32_t full = (1u << bits) - 1u;
  if (cool > full || warm > full) return false;
  const auto put = [&fl](const uint32_t duty, const uint32_t top) { return fl.activeHigh ? duty : top - duty; };
  rawOwned = true;
  if (hz != rawHz || bits != rawBits) {
    // The same duty is up to eight times brighter on the coarser timer, so go
    // dark for one PWM period (under a third of a millisecond) while it changes.
    const uint32_t oldFull = (1u << (rawBits ? rawBits : fl.pwmResolutionBits)) - 1u;
    ledcWrite(fl.gpio, put(0, oldFull));
    ledcWrite(fl.gpioWarm, put(0, oldFull));
    delayMicroseconds(300);
    // Both pins may share a timer; setting it twice to the same values is harmless.
    if (!ledcChangeFrequency(fl.gpio, hz, bits) || !ledcChangeFrequency(fl.gpioWarm, hz, bits)) {
      LOG_ERR("LIGHT", "PWM %u Hz %u bit refused", static_cast<unsigned>(hz), bits);
      rawHz = 0;
      return false;
    }
    rawHz = hz;
    rawBits = bits;
  }
  return ledcWrite(fl.gpio, put(cool, full)) && ledcWrite(fl.gpioWarm, put(warm, full));
}

bool HalFrontlight::takeRequest() {
  const bool taken = requested;
  requested = false;
  return taken;
}

void HalFrontlight::report(const uint8_t brightness, const uint8_t warmth, const bool on) {
  lastBrightness = brightness;
  lastWarmth = warmth;
  lit = on;
}
#endif
