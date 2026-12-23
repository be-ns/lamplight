#pragma once

#include <GfxRenderer.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "Epub/LampLayout.h"

// Where the text of a page sits, as margins from the screen edges. Layout,
// selection, links and highlights all use this one, so they cannot drift apart.
struct PageFrame {
  int top = 0;
  int right = 0;
  int bottom = 0;
  int left = 0;
  bool holdsFolio = false;  // else the caller adds room for CrossPoint's status bar

  static PageFrame of(const GfxRenderer& renderer) {
    PageFrame frame;
    renderer.getOrientedViewableTRBL(&frame.top, &frame.right, &frame.bottom, &frame.left);
#if LAMPLIGHT
    if (lamplight::layoutOn) {
      // The design gives baselines, and faces differ in the room they take above and below them.
      const int fontId = SETTINGS.getReaderFontId();
      const int ascender = renderer.getFontAscenderSize(fontId);
      const int descender = std::max(0, renderer.getLineHeight(fontId) - ascender);
      // The margin setting widens the frame from here.
      const int extra = SETTINGS.screenMargin - CrossPointSettings::SCREEN_MARGIN_MIN;
      frame.top = std::max(frame.top, FIRST_BASELINE + extra - ascender);
      frame.right = std::max(frame.right, SIDE + extra);
      frame.bottom = std::max(frame.bottom, BELOW_LAST_BASELINE - descender);
      frame.left = std::max(frame.left, SIDE + extra);
      frame.holdsFolio = true;
      return frame;
    }
#endif
    frame.top += SETTINGS.screenMargin;
    frame.right += SETTINGS.screenMargin;
    frame.left += SETTINGS.screenMargin;
    return frame;
  }

  static constexpr int FIRST_BASELINE = 62;
  static constexpr int BELOW_LAST_BASELINE = 92;  // holds the folio
  static constexpr int RULE_FROM_BOTTOM = 52;
  static constexpr int FOLIO_FROM_BOTTOM = 20;  // its baseline
  static constexpr int SIDE = 28;
};
