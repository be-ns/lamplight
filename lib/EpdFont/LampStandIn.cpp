#include "LampStandIn.h"

#if LAMPLIGHT

#include <Utf8.h>

#include <algorithm>
#include <cstring>
#include <iterator>

namespace lamplight {
namespace {

// One way to write a character with others. Sorted by `cp`; the rows of one character are in
// order of choice. Unused places of `to` are 0.
struct Row {
  uint16_t cp;
  char16_t to[3];
};

constexpr Row ROWS[] = {
    {0x00A0, {' '}},            // no-break space
    {0x00B5, {0x03BC}},         // micro sign: Greek mu
    {0x0149, {0x02BC, 'n'}},    // n with an apostrophe before it
    {0x017F, {'s'}},            // long s
    {0x0251, {0x03B1}},         // Latin alpha
    {0x0251, {'a'}},            //
    {0x0261, {'g'}},            // script g
    {0x02B9, {0x2032}},         // modifier prime
    {0x02B9, {'\''}},           //
    {0x02BA, {0x2033}},         // modifier double prime
    {0x02BA, {'"'}},            //
    {0x02BB, {0x2018}},         // turned comma
    {0x02BB, {'\''}},           //
    {0x02BC, {0x2019}},         // modifier apostrophe
    {0x02BC, {'\''}},           //
    {0x2000, {' '}},            // spaces of a fixed width
    {0x2001, {' '}},            //
    {0x2002, {' '}},            //
    {0x2003, {' '}},            //
    {0x2004, {' '}},            //
    {0x2005, {' '}},            //
    {0x2006, {0x2009}},         //
    {0x2006, {' '}},            //
    {0x2007, {' '}},            //
    {0x2008, {0x2009}},         //
    {0x2008, {' '}},            //
    {0x2009, {' '}},            // thin space
    {0x200A, {0x2009}},         // hair space
    {0x200A, {' '}},            //
    {0x2010, {'-'}},            // hyphen
    {0x2011, {'-'}},            // no-break hyphen: like the other hyphens of the text
    {0x2012, {0x2013}},         // figure dash
    {0x2012, {'-'}},            //
    {0x2015, {0x2014}},         // horizontal bar
    {0x201B, {0x2018}},         // reversed quotation marks
    {0x201F, {0x201C}},         //
    {0x2022, {0x00B7}},         // bullet
    {0x2023, {0x2022}},         // triangular bullet
    {0x2023, {0x00B7}},         //
    {0x2024, {'.'}},            // one dot leader
    {0x2025, {'.', '.'}},       // two dot leader
    {0x2026, {'.', '.', '.'}},  // ellipsis
    {0x2027, {0x00B7}},         // hyphenation point
    {0x202F, {0x2009}},         // narrow no-break space
    {0x202F, {' '}},            //
    {0x2032, {'\''}},           // prime
    {0x2033, {'"'}},            // double prime
    {0x203C, {'!', '!'}},       // double exclamation mark
    {0x2043, {'-'}},            // hyphen bullet
    {0x2044, {'/'}},            // fraction slash
    {0x2047, {'?', '?'}},       //
    {0x2048, {'?', '!'}},       //
    {0x2049, {'!', '?'}},       //
    {0x205F, {' '}},            // medium mathematical space
    {0x207B, {'-'}},            // raised minus
    {0x208B, {'-'}},            // lowered minus
    {0x2103, {0x00B0, 'C'}},    // degree Celsius
    {0x2109, {0x00B0, 'F'}},    // degree Fahrenheit
    {0x2116, {'N', 'o'}},       // numero sign
    {0x2126, {0x03A9}},         // ohm sign: Greek omega
    {0x212A, {'K'}},            // kelvin sign
    {0x212B, {0x00C5}},         // angstrom sign
    {0x2212, {0x2013}},         // minus
    {0x2212, {'-'}},            //
    {0x2215, {'/'}},            // division slash
    {0x2217, {'*'}},            // asterisk operator
    {0x2219, {0x00B7}},         // bullet operator
    {0x2236, {':'}},            // ratio
    {0x223C, {'~'}},            // tilde operator
    {0x22C5, {0x00B7}},         // dot operator
    {0x25CF, {0x2022}},         // black circle
    {0x2713, {0x221A}},         // check marks, as press writes them
    {0x2714, {0x221A}},         //
    {0x2715, {0x00D7}},         // crosses
    {0x2717, {0x00D7}},         //
    {0x2718, {0x00D7}},         //
    {0x3000, {' '}},            // ideographic space
    {0xFB00, {'f', 'f'}},       // ligatures written as characters
    {0xFB01, {'f', 'i'}},       //
    {0xFB02, {'f', 'l'}},       //
    {0xFB03, {'f', 'f', 'i'}},  //
    {0xFB04, {'f', 'f', 'l'}},  //
    {0xFB05, {'s', 't'}},       //
    {0xFB06, {'s', 't'}},       //
};

// The fractions that have a character of their own. Sorted by `cp`.
struct Fraction {
  uint16_t cp;
  uint8_t numerator;
  uint8_t denominator;
};

constexpr Fraction FRACTIONS[] = {
    {0x00BC, 1, 4}, {0x00BD, 1, 2}, {0x00BE, 3, 4}, {0x2150, 1, 7}, {0x2151, 1, 9}, {0x2152, 1, 10}, {0x2153, 1, 3},
    {0x2154, 2, 3}, {0x2155, 1, 5}, {0x2156, 2, 5}, {0x2157, 3, 5}, {0x2158, 4, 5}, {0x2159, 1, 6},  {0x215A, 5, 6},
    {0x215B, 1, 8}, {0x215C, 3, 8}, {0x215D, 5, 8}, {0x215E, 7, 8}, {0x2189, 0, 3},
};

constexpr uint32_t FRACTION_SLASH = 0x2044;
constexpr uint32_t THIN_SPACE = 0x2009;

const Row* rowsOf(const uint32_t cp) {
  const Row* const row = std::lower_bound(std::begin(ROWS), std::end(ROWS), cp,
                                          [](const Row& r, const uint32_t value) { return r.cp < value; });
  return row != std::end(ROWS) && row->cp == cp ? row : nullptr;
}

// One character for `cp` that the font has: itself, or a row of one character. 0 for none.
uint32_t oneFor(const uint32_t cp, const HasGlyph has, const void* font) {
  if (has(cp, font)) return cp;
  for (const Row* row = rowsOf(cp); row && row != std::end(ROWS) && row->cp == cp; ++row) {
    if (row->to[1] == 0 && has(row->to[0], font)) return row->to[0];
  }
  return 0;
}

StandIn fromRows(const uint32_t cp, const HasGlyph has, const void* font) {
  for (const Row* row = rowsOf(cp); row && row != std::end(ROWS) && row->cp == cp; ++row) {
    // The parts of a longer row may have a stand-in of their own, one step deep.
    const bool single = row->to[1] == 0;
    StandIn found;
    for (const char16_t part : row->to) {
      if (part == 0) break;
      const uint32_t drawn = single ? (has(part, font) ? part : 0) : oneFor(part, has, font);
      if (drawn == 0) {
        found.count = 0;
        break;
      }
      found.cps[found.count++] = drawn;
    }
    if (found.count > 0) return found;
  }
  return {};
}

constexpr uint32_t raised(const uint8_t digit) {
  return digit == 1 ? 0x00B9 : digit == 2 || digit == 3 ? 0x00B0 + digit : 0x2070 + digit;
}
constexpr uint32_t lowered(const uint8_t digit) { return 0x2080 + digit; }
constexpr uint32_t plain(const uint8_t digit) { return '0' + digit; }

// Small figures above and below the line when the font has them, as in its own fractions.
// Else plain digits.
StandIn fromFractions(const uint32_t cp, const HasGlyph has, const void* font) {
  const Fraction* const fraction =
      std::lower_bound(std::begin(FRACTIONS), std::end(FRACTIONS), cp,
                       [](const Fraction& f, const uint32_t value) { return f.cp < value; });
  if (fraction == std::end(FRACTIONS) || fraction->cp != cp) return {};
  const uint32_t slash = oneFor(FRACTION_SLASH, has, font);
  if (slash == 0) return {};
  for (const bool smallFigures : {true, false}) {
    StandIn found;
    found.plainFraction = !smallFigures;
    const auto add = [&found](const uint8_t number, uint32_t (*const figure)(uint8_t)) {
      if (number >= 10) found.cps[found.count++] = figure(number / 10);
      found.cps[found.count++] = figure(number % 10);
    };
    add(fraction->numerator, smallFigures ? raised : plain);
    found.cps[found.count++] = slash;
    add(fraction->denominator, smallFigures ? lowered : plain);
    if (std::all_of(found.cps, found.cps + found.count, [&](const uint32_t part) { return has(part, font); })) {
      return found;
    }
  }
  return {};
}

// Marks the renderer sets well: it centers a mark on its letter, above or below.
// A horn or an ogonek hangs on one side, and a stroke runs through the letter.
constexpr bool isAbove(const uint32_t mark) { return (mark >= 0x0300 && mark <= 0x0314) || mark == 0x0342; }
constexpr bool isBelow(const uint32_t mark) {
  return (mark >= 0x0323 && mark <= 0x0327) || (mark >= 0x0329 && mark <= 0x0333);
}

// Where the letters with marks are: Latin, Greek and their extensions.
constexpr bool mayHaveMarks(const uint32_t cp) {
  return (cp >= 0x00C0 && cp <= 0x024F) || (cp >= 0x0370 && cp <= 0x03FF) || (cp >= 0x1E00 && cp <= 0x1FFF);
}

StandIn fromLetter(const uint32_t cp, const HasGlyph has, const void* font) {
  if (!mayHaveMarks(cp)) return {};
  constexpr int MOST_MARKS = 3;
  uint32_t marks[MOST_MARKS];
  int count = 0;
  uint32_t letter = cp;
  while (!has(letter, font)) {
    uint32_t base = 0;
    uint32_t mark = 0;
    if (count == MOST_MARKS || !utf8DecomposePair(letter, base, mark)) return {};
    marks[count++] = mark;
    letter = base;
  }
  if (count == 0) return {};
  StandIn found;
  found.cps[found.count++] = letter;
  // The mark nearest to the letter was found last. One above and one below: two on the same
  // side would be drawn into each other.
  bool above = false;
  bool below = false;
  while (count > 0) {
    const uint32_t mark = marks[--count];
    bool& taken = isAbove(mark) ? above : below;
    if ((!isAbove(mark) && !isBelow(mark)) || taken || !has(mark, font)) continue;
    taken = true;
    found.cps[found.count++] = mark;
  }
  return found;
}

}  // namespace

StandIn standInFor(const uint32_t cp, const HasGlyph has, const void* font) {
  if (!mayHaveStandIn(cp)) return {};
  StandIn found = fromRows(cp, has, font);
  if (found.count == 0) found = fromFractions(cp, has, font);
  if (found.count == 0) found = fromLetter(cp, has, font);
  return found;
}

uint32_t singleStandInFor(const uint32_t cp, const HasGlyph has, const void* font) {
  const StandIn found = standInFor(cp, has, font);
  if (found.count == 0) return 0;
  // A letter with its marks: the letter alone.
  const bool oneLetter = std::all_of(found.cps + 1, found.cps + found.count,
                                     [](const uint32_t part) { return utf8IsCombiningMark(part); });
  return oneLetter ? found.cps[0] : 0;
}

namespace {
struct Face {
  const EpdFontFamily& font;
  EpdFontFamily::Style style;
};

bool faceHas(const uint32_t cp, const void* face) {
  const Face& asked = *static_cast<const Face*>(face);
  return asked.font.hasCodepoint(cp, asked.style);
}
}  // namespace

uint32_t edgeOfStandIn(const uint32_t cp, const EpdFontFamily& font, const EpdFontFamily::Style style,
                       const bool last) {
  const Face face{font, style};
  if (faceHas(cp, &face)) return cp;
  const StandIn found = standInFor(cp, faceHas, &face);
  if (found.count == 0) return cp;
  if (!last) return found.cps[0];
  uint8_t at = found.count - 1;
  while (at > 0 && utf8IsCombiningMark(found.cps[at])) --at;  // a mark sits on its letter
  return found.cps[at];
}

const char* withStandIns(const char* text, std::string& buffer, const EpdFontFamily& font,
                         const EpdFontFamily::Style style) {
  const Face face{font, style};
  const HasGlyph has = faceHas;

  std::string changed;  // stays empty until the first stand-in
  const auto* const begin = reinterpret_cast<const unsigned char*>(text);
  const unsigned char* copied = begin;
  uint32_t before = 0;
  for (const unsigned char* p = begin; *p;) {
    if (*p < 0x80) {
      before = *p++;
      continue;
    }
    const unsigned char* const start = p;
    const uint32_t cp = utf8NextCodepoint(&p);
    const bool afterDigit = before >= '0' && before <= '9';
    before = cp;
    if (!mayHaveStandIn(cp) || has(cp, &face)) continue;
    const StandIn found = standInFor(cp, has, &face);
    if (found.count == 0) continue;
    if (copied == begin) changed.reserve(strlen(text) + 4 * StandIn::MOST);
    changed.append(reinterpret_cast<const char*>(copied), start - copied);
    if (found.plainFraction && afterDigit) utf8AppendCodepoint(has(THIN_SPACE, &face) ? THIN_SPACE : ' ', changed);
    for (uint8_t i = 0; i < found.count; ++i) utf8AppendCodepoint(found.cps[i], changed);
    copied = p;
  }
  if (copied == begin) return text;
  changed.append(reinterpret_cast<const char*>(copied));
  buffer.swap(changed);
  return buffer.c_str();
}

}  // namespace lamplight

#endif
