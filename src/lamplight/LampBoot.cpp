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

void bootBegin(const bool crashed) {
  uint8_t saved = 0;
  Preferences prefs;
  if (prefs.begin(NVS_NAMESPACE, true)) {
    saved = prefs.getUChar(NVS_CRASHES, 0);
    prefs.end();
  }
  crashes = SafeMode::countAtBoot(saved, crashed);
  if (crashes != saved) saveCrashes();
  allowed = SafeMode::lamplightAllowed(crashes);
  if (!allowed) LOG_ERR("LAMP", "Safe mode after %u crashes", crashes);
}

void bootTick() {
  if (crashes == 0 || millis() < SafeMode::HEALTHY_MS) return;
  crashes = 0;
  saveCrashes();
}

bool enabled() { return allowed; }
}  // namespace lamplight

#endif
