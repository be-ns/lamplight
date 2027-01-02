#pragma once

#if LAMPLIGHT

#include <EpdFontFamily.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "LampFonts.h"
#include "Ornaments.h"

class GfxRenderer;

struct LampRect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  constexpr bool contains(const int px, const int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  constexpr int right() const { return x + w; }
  constexpr int bottom() const { return y + h; }
};

// A kind of text: typeface, size in points and style.
struct LampType {
  LampFonts::Face face;
  uint8_t points;
  EpdFontFamily::Style style = EpdFontFamily::REGULAR;
};

namespace lamptype {
inline constexpr auto TEXT = LampFonts::Face::Text;
inline constexpr auto DISPLAY_CUT = LampFonts::Face::Display;

inline constexpr LampType BODY{TEXT, 15};
inline constexpr LampType NOTE{TEXT, 13};
inline constexpr LampType META{TEXT, 13, EpdFontFamily::ITALIC};
inline constexpr LampType STANDFIRST{TEXT, 14, EpdFontFamily::ITALIC};
inline constexpr LampType BYLINE{TEXT, 13, EpdFontFamily::ITALIC};
inline constexpr LampType LABEL{TEXT, 10, EpdFontFamily::BOLD};
inline constexpr LampType TITLE_HOME{DISPLAY_CUT, 24};
inline constexpr LampType TITLE_LEAD{DISPLAY_CUT, 17};
inline constexpr LampType TITLE_CONTENTS{DISPLAY_CUT, 16};
inline constexpr LampType TITLE_ROW{DISPLAY_CUT, 15};
inline constexpr LampType NUMERAL_LEAD{DISPLAY_CUT, 56};
inline constexpr LampType NUMERAL_ISSUE{DISPLAY_CUT, 27};
inline constexpr LampType NUMERAL_TIME{DISPLAY_CUT, 21, EpdFontFamily::ITALIC};
inline constexpr LampType HEADING{DISPLAY_CUT, 18, EpdFontFamily::ITALIC};
inline constexpr LampType HEADING_FINISH{DISPLAY_CUT, 28, EpdFontFamily::ITALIC};
inline constexpr LampType BUTTON{DISPLAY_CUT, 18};
inline constexpr LampType BUTTON_SMALL{DISPLAY_CUT, 15};
}  // namespace lamptype

// Draws Lamplight's screens: text by its baseline, rules, joints and ornaments. Use it
// under RenderLock. docs/lamplight/spec.md, "Design".
class LampPen {
 public:
  enum class Align : uint8_t { Left, Center, Right };

  // `originX` moves everything to the right, for a sheet over a page that lies on its side.
  explicit LampPen(GfxRenderer& renderer, const int originX = 0) : renderer(renderer), originX(originX) {}

  static std::string capitals(std::string_view text);
  int width(const LampType& type, const std::string& text);
  // Height of a capital in the Lamplight faces.
  static constexpr int capHeight(const LampType& type) { return type.points * 150 * 64 / (72 * 100); }
  // `x` is the left edge, the middle or the right edge. Text wider than `room` ends in an ellipsis.
  // The right edge is where the ink ends: the last letter may lean past its own width.
  void text(const LampType& type, int x, int baseline, const std::string& text, Align align = Align::Left, int room = 0,
            bool black = true);
  // Bold capitals with air between them. Pass the text as it is written. Its ink starts at a left
  // edge and ends at a right one.
  void label(int x, int baseline, std::string_view text, Align align = Align::Left, int room = 0, bool black = true);
  int labelWidth(std::string_view text);
  // At most `maxLines` even lines. `whole`, when given, is false when the end had to go.
  std::vector<std::string> lines(const LampType& type, const std::string& text, int width, size_t maxLines,
                                 bool* whole = nullptr);

  void fill(const LampRect& rect, bool black = true);
  void frame(const LampRect& rect, int thickness = 1);
  void across(int fromX, int toX, int y, int thickness = 1);
  void down(int x, int fromY, int toY, int thickness = 1);
  void doubleRule(int fromX, int toX, int y);  // 2 px, a gap of 3 and 1 px
  void dotted(int fromX, int toX, int y);
  void node(int x, int y, int radius, bool black = true);
  void star(int x, int y, int radius, bool black = true);  // four thin points
  void ornament(const lamplight::Ornament& ornament, int centerX, int centerY, bool black = true);
  // A few words in a frame over the foot of the screen, for a moment. What is under them goes on as it was.
  void footNote(const std::string& words);

 private:
  int font(const LampType& type);

  GfxRenderer& renderer;
  const int originX;
};

#endif
