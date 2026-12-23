#include "LampSettingsRows.h"

#if LAMPLIGHT

#include <BoardConfig.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <functional>
#include <memory>

#include "CrossPointSettings.h"
#include "LampBoot.h"
#include "LampNight.h"
#include "OpdsServerStore.h"
#include "SilentRestart.h"
#include "activities/ActivityManager.h"
#include "activities/settings/SettingsActivity.h"
#include "screens/LampLowestScreen.h"

namespace lamplight {
namespace {
SettingInfo door(const StrId name, std::function<void()> open) {
  SettingInfo row = SettingInfo::Action(name, SettingAction::None);
  row.valueSetter = [open = std::move(open)](uint8_t) { open(); };
  return row;
}

SettingInfo onOff(const StrId name, std::function<uint8_t()> get, std::function<void(uint8_t)> set) {
  return SettingInfo::DynamicEnum(name, {StrId::STR_STATE_OFF, StrId::STR_STATE_ON}, std::move(get), std::move(set));
}

// Lamplight starts and stops with the reader. In safe mode it is off while the switch is on.
void switchLamplight(uint8_t) {
  SETTINGS.lamplight = enabled() ? 0 : 1;
  SETTINGS.saveToFile();
  forgetCrashes();
  silentRestart();  // to Home, where the difference shows
}
}  // namespace

void addSettingsRows(const SettingsSection section, std::vector<SettingInfo>& rows, GfxRenderer& renderer,
                     MappedInputManager& input) {
  switch (section) {
    case SettingsSection::General:
      rows.push_back(onOff(StrId::STR_LAMP_LAMPLIGHT, [] { return enabled() ? 1 : 0; }, switchLamplight));
      break;
    case SettingsSection::Light:
      if (!LAMP_NIGHT.present()) break;
      rows.push_back(door(StrId::STR_LAMP_LOWEST_TITLE, [&renderer, &input] {
        if (auto screen = makeUniqueNoThrow<LampLowestScreen>(renderer, input)) {
          activityManager.pushActivity(std::move(screen));
        } else {
          LOG_ERR("LAMP", "OOM: lowest light");
        }
      }));
      rows.push_back(onOff(
          StrId::STR_LAMP_INVERT_AT_NIGHT, [] { return SETTINGS.whiteAtNight; },
          [](const uint8_t on) { SETTINGS.whiteAtNight = on; }));
      rows.push_back(onOff(
          StrId::STR_LAMP_STEADY, [] { return LAMP_NIGHT.isSteady() ? 1 : 0; },
          [](const uint8_t on) { LAMP_NIGHT.setSteady(on != 0); }));
      break;
    case SettingsSection::Reader:
      if (!enabled()) break;
      rows.push_back(onOff(
          StrId::STR_LAMP_CLEAN_AFTER_NIGHT, [] { return SETTINGS.cleanAfterNight; },
          [](const uint8_t on) { SETTINGS.cleanAfterNight = on; }));
      rows.push_back(onOff(
          StrId::STR_LAMP_MARGIN_DRAWINGS, [] { return SETTINGS.marginDrawings; },
          [](const uint8_t on) { SETTINGS.marginDrawings = on; }));
      break;
    case SettingsSection::Network:
      if (!enabled()) break;  // CrossPoint's home has them
      rows.push_back(door(StrId::STR_LAMP_FILES, [] { activityManager.goToFileBrowser(); }));
      rows.push_back(door(StrId::STR_LIBRARY, [] { activityManager.goToLibrary(); }));
      rows.push_back(door(StrId::STR_FILE_TRANSFER, [] { activityManager.goToFileTransfer(); }));
#if FREEINK_CAP_USB_MSC
      rows.push_back(door(StrId::STR_USB_DRIVE, [] { activityManager.goToUsbDrive(); }));
#endif
      if (OPDS_STORE.hasServers()) {
        rows.push_back(door(StrId::STR_OPDS_BROWSER, [] { activityManager.goToBrowser(); }));
      }
      if (SETTINGS.pluginsEnabled) rows.push_back(door(StrId::STR_PLUGIN_HUB, [] { activityManager.goToPlugins(); }));
      break;
    default:
      break;
  }
}
}  // namespace lamplight

#endif
