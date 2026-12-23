#pragma once

#include <I18n.h>

#include <cstddef>
#include <cstdint>

// Top-level groups on the Settings screen, in display order. End doubles as
// "no section" where one is optional.
enum class SettingsSection : uint8_t {
  General,
  Display,
#if LAMPLIGHT
  Light,
#endif
  Reader,
  Controls,
  Library,
  Network,
  End
};

inline constexpr size_t SETTINGS_SECTION_COUNT = static_cast<size_t>(SettingsSection::End);

inline constexpr StrId SETTINGS_SECTION_TITLES[SETTINGS_SECTION_COUNT] = {
    StrId::STR_SETTINGS_GENERAL, StrId::STR_CAT_DISPLAY,
#if LAMPLIGHT
    StrId::STR_LAMP_LIGHT,
#endif
    StrId::STR_CAT_READER,       StrId::STR_CAT_CONTROLS, StrId::STR_LIBRARY,
#if LAMPLIGHT
    StrId::STR_LAMP_CARD,
#else
    StrId::STR_SETTINGS_NETWORK,
#endif
};
