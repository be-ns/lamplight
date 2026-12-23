#include "LampBoot.h"

#if LAMPLIGHT

#include <Arduino.h>
#include <Logging.h>
#include <Preferences.h>

#include "LampLight.h"

namespace lamplight {
namespace {
constexpr const char* NVS_NAMESPACE = "lamplight";
constexpr const char* NVS_CRASHES = "crashes";
bool allowed = false;
bool troubled = true;
uint8_t crashes = 0;

void saveCrashes() {
  Preferences prefs;
  if (!prefs.begin(NVS_NAMESPACE, false)) {
    LOG_ERR("LAMP", "Could not open NVS");
    return;
  }
  prefs.putUChar(NVS_CRASHES, crashes);
  prefs.end();
}
}  // namespace

void bootBegin(const bool crashed, const bool wanted) {
  uint8_t saved = 0;
  Preferences prefs;
  if (prefs.begin(NVS_NAMESPACE, true)) {
    saved = prefs.getUChar(NVS_CRASHES, 0);
    prefs.end();
  }
  crashes = SafeMode::countAtBoot(saved, crashed);
  if (crashes != saved) saveCrashes();
  const bool safe = !SafeMode::lamplightAllowed(crashes);
  troubled = safe;
  allowed = wanted && !safe;
  if (safe) LOG_ERR("LAMP", "Safe mode after %u crashes", crashes);
}

void bootTick(const bool onCrashReport) {
  static uint32_t healthySince = 0;
  const uint32_t now = millis();
  if (onCrashReport) healthySince = now;
  if (crashes == 0 || now - healthySince < SafeMode::HEALTHY_MS) return;
  forgetCrashes();
}

void forgetCrashes() {
  crashes = 0;
  saveCrashes();
}

bool enabled() { return allowed; }

bool troubledStart() { return troubled; }
}  // namespace lamplight

#endif
