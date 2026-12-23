#pragma once

#if LAMPLIGHT

#include <cstring>

#include "CrossPointSettings.h"
#include "LampFonts.h"

// Where Lamplight starts from other settings than CrossPoint.
namespace lamplight {

struct Default {
  uint8_t CrossPointSettings::* field;
  uint8_t crosspoint;
  uint8_t lamplight;
};

inline constexpr auto keyAction = [](const HomeButtonAction action) { return static_cast<uint8_t>(action); };

inline constexpr Default DEFAULTS[] = {
    // Type
    {&CrossPointSettings::fontPointSize, CrossPointSettings::DEFAULT_FONT_POINT_SIZE, 15},
    {&CrossPointSettings::lineSpacing, CrossPointSettings::LINE_SPACING_120, CrossPointSettings::LINE_SPACING_110},
    {&CrossPointSettings::hyphenationEnabled, 0, 1},
    {&CrossPointSettings::extraParagraphSpacing, 1, 0},
    {&CrossPointSettings::paragraphIndentSpaces, 2, 5},
    // One quiet line under the page, and no percentages
    {&CrossPointSettings::statusBarChapterPageCount, 1, 0},
    {&CrossPointSettings::statusBarBookProgressPercentage, 1, 0},
    {&CrossPointSettings::statusBarTitle, CrossPointSettings::CHAPTER_TITLE, CrossPointSettings::HIDE_TITLE},
    {&CrossPointSettings::statusBarBattery, 1, 0},
    // Touch
    {&CrossPointSettings::pageTurnGesture, CrossPointSettings::SWIPE_ONLY, CrossPointSettings::TAP_AND_SWIPE},
    {&CrossPointSettings::previousPageGesture, CrossPointSettings::SWIPE_ONLY, CrossPointSettings::TAP_AND_SWIPE},
    {&CrossPointSettings::edgeLightSwipes, 0, 1},
    // Home key: a tap is Night, holding it goes home
    {&CrossPointSettings::homeButtonTapAction, keyAction(HomeButtonAction::Home),
     keyAction(HomeButtonAction::NightLight)},
    {&CrossPointSettings::homeButtonDoubleTapAction, keyAction(HomeButtonAction::ToggleFrontlight),
     keyAction(HomeButtonAction::Ignore)},
    {&CrossPointSettings::homeButtonLongPressAction, keyAction(HomeButtonAction::ReaderMenu),
     keyAction(HomeButtonAction::Home)},
    {&CrossPointSettings::frontlightWarmth, 50, 60},
    {&CrossPointSettings::sleepScreen, CrossPointSettings::DARK, CrossPointSettings::COVER},
};

inline void applyDefaults(CrossPointSettings& settings) {
  for (const Default& row : DEFAULTS) settings.*row.field = row.lamplight;
  strncpy(settings.sdFontFamilyName, LampFonts::DAY, sizeof(settings.sdFontFamilyName) - 1);
}

// A file CrossPoint wrote holds its defaults for everything never touched. The first
// time, give those Lamplight's defaults; anything that differs was a choice and stays.
inline void adoptSettings(CrossPointSettings& settings) {
  for (const Default& row : DEFAULTS) {
    if (settings.*row.field == row.crosspoint) settings.*row.field = row.lamplight;
  }
  const uint8_t home = keyAction(HomeButtonAction::Home);
  if (settings.homeButtonTapAction != home && settings.homeButtonDoubleTapAction != home) {
    settings.homeButtonLongPressAction = home;  // the key must still lead home
  }
  if (settings.sdFontFamilyName[0] == '\0') {
    strncpy(settings.sdFontFamilyName, LampFonts::DAY, sizeof(settings.sdFontFamilyName) - 1);
  }
}

}  // namespace lamplight

#endif
