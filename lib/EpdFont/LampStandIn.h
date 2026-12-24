#pragma once

#if LAMPLIGHT

#include <cstdint>
#include <string>

#include "EpdFontFamily.h"

// What is drawn for a character that a font has no glyph for. The fonts on the card hold the
// letters of the magazine, and books bring others: a degree sign in one piece, a fifth, a letter
// with a line below it. In this order:
//   1. a character or a few that read the same, from a short table, when the font has those;
//   2. the letter without its mark, and the mark after it when the font has it as a combining mark;
//   3. nothing: the font's box for unknown characters shows. That is the truth for Chinese,
//      Japanese and emoji, which no font on the card has.
// A font that has the character always draws its own glyph.
namespace lamplight {

struct StandIn {
  static constexpr uint8_t MOST = 5;
  uint32_t cps[MOST] = {};
  uint8_t count = 0;  // 0: nothing stands in
  // A fraction in plain digits. After a whole number it needs a gap: 2 1/5 is not 21/5.
  bool plainFraction = false;
};

// Whether the font in question has a glyph for cp.
using HasGlyph = bool (*)(uint32_t cp, const void* font);

// Only these can have a stand-in. Text in other scripts is never looked up.
constexpr bool mayHaveStandIn(const uint32_t cp) {
  return (cp >= 0x00A0 && cp <= 0x03FF) || (cp >= 0x1E00 && cp <= 0x27FF) || cp == 0x3000 ||
         (cp >= 0xFB00 && cp <= 0xFB06);
}

// For cp, which the font lacks. Every character of the answer is one the font has.
StandIn standInFor(uint32_t cp, HasGlyph has, const void* font);

// The same where only one glyph fits, as in a drop cap: the stand-in when it is one character,
// or the letter without its marks. 0 when there is none.
uint32_t singleStandInFor(uint32_t cp, HasGlyph has, const void* font);

// `text` as this font draws it. Returns `text` itself when nothing changes, which is nearly always,
// else `buffer`. Measuring and drawing both read the result, so they agree. `text` may be `buffer`.
const char* withStandIns(const char* text, std::string& buffer, const EpdFontFamily& font, EpdFontFamily::Style style);

// The first or the last letter of what is drawn for cp. Words are set side by side by their
// outer letters, and the kerning there has to be that of the letters on the page.
uint32_t edgeOfStandIn(uint32_t cp, const EpdFontFamily& font, EpdFontFamily::Style style, bool last);
inline uint32_t edgeOf(const uint32_t cp, const EpdFontFamily& font, const EpdFontFamily::Style style,
                       const bool last) {
  return mayHaveStandIn(cp) ? edgeOfStandIn(cp, font, style, last) : cp;
}

// A quick no for the text of most words.
inline bool beyondAscii(const char* text) {
  for (; *text; ++text) {
    if (static_cast<unsigned char>(*text) >= 0x80) return true;
  }
  return false;
}

}  // namespace lamplight

#endif
