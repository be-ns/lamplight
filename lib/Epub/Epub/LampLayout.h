#pragma once

#if LAMPLIGHT

#include <cstdint>

namespace lamplight {
// Lamplight's page: its fonts, frame, line breaker and line grid. Safe mode turns it
// off once at boot, before anything is laid out, and CrossPoint's own page returns.
inline bool layoutOn = true;

// The short rule above the heading of a section and above the notes, in pixels of the X4 Pro.
inline constexpr int RULE_WIDTH = 96;
inline constexpr int RULE_ABOVE_BASELINE = 28;
// Between the capitals of a heading, and between its words in percent of a space.
inline constexpr int HEADING_TRACKING = 2;
inline constexpr int HEADING_WORD_SPACE = 160;
// Characters that only steer lines, letters or direction, and never show: zero-width spaces, joiners,
// direction marks, the unseen signs of mathematics, the selectors that pick a plain or a colored
// symbol or a variant of a sign, and tags.
constexpr bool drawsNothing(const uint32_t cp) {
  return (cp >= 0x200B && cp <= 0x200F) || (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2060 && cp <= 0x206F) ||
         (cp >= 0xFE00 && cp <= 0xFE0F) || cp == 0xFEFF || (cp >= 0xE0000 && cp <= 0xE0FFF);
}
}  // namespace lamplight

#endif
