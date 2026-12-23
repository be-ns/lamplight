#pragma once

#if LAMPLIGHT

#include <ArduinoJson.h>

#include <algorithm>
#include <cstring>
#include <iterator>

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
    {&CrossPointSettings::frontlightWarmth, 50, 60},
    {&CrossPointSettings::sleepScreen, CrossPointSettings::DARK, CrossPointSettings::COVER},
    {&CrossPointSettings::sleepScreenCoverMode, CrossPointSettings::FIT, CrossPointSettings::CROP},
};

// Home key: a tap is Night, holding it goes home.
inline constexpr Default HOME_KEY[] = {
    {&CrossPointSettings::homeButtonTapAction, keyAction(HomeButtonAction::Home),
     keyAction(HomeButtonAction::NightLight)},
    {&CrossPointSettings::homeButtonDoubleTapAction, keyAction(HomeButtonAction::ToggleFrontlight),
     keyAction(HomeButtonAction::Ignore)},
    {&CrossPointSettings::homeButtonLongPressAction, keyAction(HomeButtonAction::ReaderMenu),
     keyAction(HomeButtonAction::Home)},
};

inline void applyDefaults(CrossPointSettings& settings) {
  for (const Default& row : DEFAULTS) settings.*row.field = row.lamplight;
  for (const Default& row : HOME_KEY) settings.*row.field = row.lamplight;
  strncpy(settings.sdFontFamilyName, LampFonts::DAY, sizeof(settings.sdFontFamilyName) - 1);
  strncpy(settings.uiFontFamilyName, LampFonts::DAY, sizeof(settings.uiFontFamilyName) - 1);
}

// Before reading a file that CrossPoint wrote: what it leaves out means CrossPoint's default.
inline void applyCrossPointDefaults(CrossPointSettings& settings) {
  for (const Default& row : DEFAULTS) settings.*row.field = row.crosspoint;
  for (const Default& row : HOME_KEY) settings.*row.field = row.crosspoint;
}

// After reading it. It holds CrossPoint's defaults for everything never touched. The first
// time, give those Lamplight's defaults; anything that differs was a choice and stays.
inline void adoptSettings(CrossPointSettings& settings, const JsonVariantConst doc) {
  // Files older than a setting have it filled in from an earlier one.
  if (doc["paragraphIndentSpaces"].isNull()) settings.paragraphIndentSpaces = 2;
  if (doc["homeButtonLongPressAction"].isNull() &&
      settings.longPressMenuFunction == CrossPointSettings::LP_MENU_DISABLED) {
    settings.homeButtonLongPressAction = keyAction(HomeButtonAction::ReaderMenu);
  }
  // Paragraphs need an indent or a space: no indent was chosen together with the space.
  const bool choseSpace = settings.paragraphIndentSpaces == 0;
  for (const Default& row : DEFAULTS) {
    if (settings.*row.field == row.crosspoint) settings.*row.field = row.lamplight;
  }
  if (choseSpace) settings.extraParagraphSpacing = 1;
  // The three presses belong together: one changed press keeps all three.
  const auto untouched = [&settings](const Default& row) { return settings.*row.field == row.crosspoint; };
  if (std::all_of(std::begin(HOME_KEY), std::end(HOME_KEY), untouched)) {
    for (const Default& row : HOME_KEY) settings.*row.field = row.lamplight;
  }
  // Font 0 was Noto Serif, the default for as long as it was built in, and no later version writes it. Up to 1.4,
  // which kept the size as one of four, Noto Sans was a choice.
  const char* const cardFont = doc["sdFontFamilyName"] | "";
  const int font = doc["fontFamily"] | -1;
  const bool choseSans = font == CrossPointSettings::STORED_NOTOSANS &&
                         (doc["fontSize"] | 255) <= CrossPointSettings::LEGACY_FONT_SIZE_MAX;
  const bool untouchedFont = font == CrossPointSettings::LEGACY_NOTOSERIF || settings.sdFontFamilyName[0] == '\0';
  if (cardFont[0] == '\0' && untouchedFont && !choseSans) {
    strncpy(settings.sdFontFamilyName, LampFonts::DAY, sizeof(settings.sdFontFamilyName) - 1);
  }
  if (settings.uiFontFamilyName[0] == '\0') {
    strncpy(settings.uiFontFamilyName, LampFonts::DAY, sizeof(settings.uiFontFamilyName) - 1);
  }
}

}  // namespace lamplight

#endif
