#pragma once

#include <cstdint>

#include "VectorFontSupport.h"

#if CROSSPOINT_VECTOR_FONTS
#include <FtFont.h>
#endif

// Hinting snaps every letter to whole pixels, and that can push its ink almost a
// pixel to one side of where the type designer put it. The gaps between letters
// then look uneven. This finds the whole-pixel shift that brings the ink back.
namespace letterfit {

// How far to move a hinted glyph. The arguments are the left and right edges of
// the ink in 1/64 pixel, unhinted and then hinted.
constexpr int shift(const int32_t left, const int32_t right, const int32_t hintedLeft, const int32_t hintedRight) {
  const int32_t twice = (left + right) - (hintedLeft + hintedRight);  // twice the distance between the centers
  return static_cast<int>((twice + 64) >> 7);                         // to the nearest pixel, halves to the right
}

#if CROSSPOINT_VECTOR_FONTS
// Fills `metrics` as FtFont::metricsGlyph26_6 does, and `shift` with the pixels to
// add to the glyph's left bearing. Loads the glyph once more than that call, so use
// it only when a glyph enters the cache.
bool measure(freeink::font::FtFont& face, uint32_t glyph, uint32_t size26_6,
             freeink::font::FtFont::GlyphMetrics& metrics, int& shift);
#endif

}  // namespace letterfit
