#include "LampPen.h"

#if LAMPLIGHT

#include <GfxRenderer.h>
#include <Utf8.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "TitleLines.h"

namespace {
// Room between capitals, in 1/16 px as glyph widths are: 1.6 px.
constexpr int LABEL_TRACKING = 26;

int toPixels(const int sixteenths) { return (sixteenths + 8) / 16; }

int leftOf(const int x, const int width, const LampPen::Align align) {
  if (align == LampPen::Align::Center) return x - width / 2;
  return align == LampPen::Align::Right ? x - width : x;
}

// How far the ink of a text reaches out of its own width. An italic f leans over the letter after
// it, and at the end of a line over the margin; the serif of a W starts before the letter does.
struct Overhang {
  int before = 0;  // left of the place where the text starts
  int after = 0;   // right of the place where the next letter would start
};

// Read from the boxes of the glyphs, placed as drawText places them. No bitmap is looked at.
Overhang overhangOf(const GfxRenderer& renderer, const int fontId, const std::string& text,
                    const EpdFontFamily::Style style) {
  const auto found = renderer.getFontMap().find(fontId);
  if (found == renderer.getFontMap().end()) return {};
  const EpdFontFamily& font = found->second;
  const char* at = text.c_str();
  int pen = 0;
  int from = 0;
  int to = 0;
  int32_t advance = 0;  // of the glyph before, in 1/16 px
  uint32_t before = 0;
  while (uint32_t cp = utf8NextCodepoint(reinterpret_cast<const unsigned char**>(&at))) {
    if (utf8IsCombiningMark(cp)) continue;  // it stands over the letter before it
    cp = font.applyLigatures(cp, at, style);
    EpdGlyph scratch;
    const EpdGlyph* glyph = font.getGlyphMetrics(cp, scratch, style);
    if (!glyph) continue;
    if (before != 0) pen += fp4::toPixel(advance + font.getKerning(before, cp, style));
    from = std::min(from, pen + glyph->left);
    to = std::max(to, pen + glyph->left + glyph->width);
    advance = glyph->advanceX;
    before = cp;
  }
  return {-from, std::max(0, to - pen - fp4::toPixel(advance))};
}

// As many whole words as fit with an ellipsis after them; part of a word when not even one does.
template <typename Measure>
std::string cutToFit(std::string text, const int width, Measure&& measure) {
  static constexpr std::string_view LOOSE = " ,;:.-";
  const std::string all = text;
  const auto trim = [&text] {
    while (!text.empty() && LOOSE.find(text.back()) != std::string_view::npos) text.pop_back();
  };
  for (trim(); !text.empty(); trim()) {
    const size_t space = text.rfind(' ');
    // "lost in…" reads worse than "lost…".
    const bool leans = space != std::string::npos && lamplight::leansOnNext(std::string_view(text).substr(space + 1));
    if (!leans && measure(text + "…") <= width) return text + "…";
    if (space == std::string::npos) break;
    text.resize(space);
  }
  text = all.substr(0, all.find(' '));
  while (!text.empty() && measure(text + "…") > width) {
    text.resize(static_cast<size_t>(utf8SafeTruncateBuffer(text.data(), static_cast<int>(text.size()) - 1)));
  }
  return text + "…";
}

// Calls `each(character, x)` for each character, x in 1/16 px, and returns the width.
template <typename Each>
int walkLabel(const GfxRenderer& renderer, const int fontId, const std::string& text, Each&& each) {
  constexpr auto STYLE = lamptype::LABEL.style;
  const auto* at = reinterpret_cast<const unsigned char*>(text.c_str());
  int x = 0;
  uint32_t before = 0;
  while (const uint32_t cp = utf8NextCodepoint(&at)) {
    if (before != 0) x += LABEL_TRACKING + renderer.getKerning(fontId, before, cp, STYLE) * 16;
    int32_t advance = 0;
    int top = 0;
    if (!renderer.getCodepointMetrics(fontId, cp, STYLE, advance, top)) continue;
    each(cp, x);
    x += advance;
    before = cp;
  }
  return toPixels(x);
}
}  // namespace

std::string LampPen::capitals(const std::string_view text) {
  const std::string source(text);
  std::string upper;
  const auto* at = reinterpret_cast<const unsigned char*>(source.c_str());
  while (const uint32_t cp = utf8NextCodepoint(&at)) utf8AppendCodepoint(utf8SmallCapsUpper(cp), upper);
  return upper;
}

int LampPen::font(const LampType& type) { return LAMP_FONTS.fontId(renderer, type.face, type.points); }

int LampPen::width(const LampType& type, const std::string& text) {
  return renderer.getTextAdvanceX(font(type), text.c_str(), type.style);
}

void LampPen::text(const LampType& type, const int x, const int baseline, const std::string& text, const Align align,
                   const int room, const bool black) {
  const int fontId = font(type);
  const auto measure = [&](const std::string& line) {
    return renderer.getTextAdvanceX(fontId, line.c_str(), type.style);
  };
  const std::string shown = room > 0 && measure(text) > room ? cutToFit(text, room, measure) : text;
  int left = leftOf(x, measure(shown), align);
  // The right edge is where the ink ends, not where the next letter would start. The left edge
  // stays the start of the first letter: the lines of a list begin at one x.
  if (align == Align::Right) left -= overhangOf(renderer, fontId, shown, type.style).after;
  renderer.drawText(fontId, originX + left, baseline - renderer.getFontAscenderSize(fontId), shown.c_str(), black,
                    type.style);
}

int LampPen::labelWidth(const std::string_view text) {
  return walkLabel(renderer, font(lamptype::LABEL), capitals(text), [](uint32_t, int) {});
}

void LampPen::label(const int x, const int baseline, const std::string_view text, const Align align, const int room,
                    const bool black) {
  const int fontId = font(lamptype::LABEL);
  const auto measure = [&](const std::string& line) { return walkLabel(renderer, fontId, line, [](uint32_t, int) {}); };
  std::string upper = capitals(text);
  if (room > 0 && measure(upper) > room) upper = cutToFit(std::move(upper), room, measure);
  const int wide = measure(upper);
  // A label stands against an edge with its ink, on both sides.
  const Overhang over = overhangOf(renderer, fontId, upper, lamptype::LABEL.style);
  int left = originX + leftOf(x, wide, align);
  if (align == Align::Left) left += over.before;
  if (align == Align::Right) left -= over.after;
  const int top = baseline - renderer.getFontAscenderSize(fontId);
  walkLabel(renderer, fontId, upper, [&](const uint32_t cp, const int at) {
    std::string one;
    utf8AppendCodepoint(cp, one);
    renderer.drawText(fontId, left + toPixels(at), top, one.c_str(), black, lamptype::LABEL.style);
  });
}

std::vector<std::string> LampPen::lines(const LampType& type, const std::string& text, const int width,
                                        const size_t maxLines, bool* whole) {
  const int fontId = font(type);
  const auto measure = [&](const std::string& line) {
    return renderer.getTextAdvanceX(fontId, line.c_str(), type.style);
  };
  auto title = lamplight::breakTitle(text, width, maxLines, measure);
  const bool endIsMissing = !title.whole;
  for (std::string& line : title.lines) {
    // A word can be wider than the line that it stands on.
    if (!(endIsMissing && &line == &title.lines.back()) && measure(line) <= width) continue;
    title.whole = false;
    line = cutToFit(std::move(line), width, measure);
  }
  if (whole) *whole = title.whole;
  return std::move(title.lines);
}

void LampPen::fill(const LampRect& rect, const bool black) {
  renderer.fillRect(originX + rect.x, rect.y, rect.w, rect.h, black);
}

void LampPen::frame(const LampRect& rect, const int thickness) {
  across(rect.x, rect.right(), rect.y, thickness);
  across(rect.x, rect.right(), rect.bottom() - thickness, thickness);
  down(rect.x, rect.y, rect.bottom(), thickness);
  down(rect.right() - thickness, rect.y, rect.bottom(), thickness);
}

void LampPen::footNote(const std::string& words) {
  constexpr int LINE = 28;
  const auto rows = lines(lamptype::NOTE, words, 392, 3);
  const int count = static_cast<int>(rows.size());
  // In the place of the folio. Three lines take a line of the page too.
  const int bottom = renderer.getScreenHeight() - 9;
  const int top = bottom - (count > 2 ? 108 : 74);
  const LampRect box{28, top, 424, bottom - top};
  fill(box, false);
  frame(box);
  int baseline = (top + bottom - (count - 1) * LINE + capHeight(lamptype::NOTE)) / 2;
  for (const std::string& row : rows) {
    text(lamptype::NOTE, 240, baseline, row, Align::Center);
    baseline += LINE;
  }
}

void LampPen::across(const int fromX, const int toX, const int y, const int thickness) {
  renderer.fillRect(originX + fromX, y, toX - fromX, thickness, true);
}

void LampPen::down(const int x, const int fromY, const int toY, const int thickness) {
  renderer.fillRect(originX + x, fromY, thickness, toY - fromY, true);
}

void LampPen::doubleRule(const int fromX, const int toX, const int y) {
  across(fromX, toX, y, 2);
  across(fromX, toX, y + 5);
}

void LampPen::dotted(const int fromX, const int toX, const int y) {
  for (int x = fromX; x < toX; x += 3) renderer.drawPixel(originX + x, y, true);
}

void LampPen::node(const int x, const int y, const int radius, const bool black) {
  for (int row = -radius; row <= radius; ++row) {
    const int half = radius - (row < 0 ? -row : row);
    renderer.fillRect(originX + x - half, y + row, 2 * half + 1, 1, black);
  }
}

void LampPen::star(const int x, const int y, const int radius, const bool black) {
  constexpr float CURVE = 0.65f;  // 1 would be a diamond, and less is thinner
  const float whole = std::pow(static_cast<float>(radius), CURVE);
  for (int row = -radius; row <= radius; ++row) {
    const float rest = whole - std::pow(static_cast<float>(std::abs(row)), CURVE);
    const int half = static_cast<int>(std::pow(std::max(rest, 0.0f), 1 / CURVE) + 0.01f);
    renderer.fillRect(originX + x - half, y + row, 2 * half + 1, 1, black);
  }
}

void LampPen::ornament(const lamplight::Ornament& ornament, const int centerX, const int centerY, const bool black) {
  const int left = originX + centerX - ornament.size / 2 + ornament.left;
  const int top = centerY - ornament.size / 2 + ornament.top;
  const int stride = (ornament.width + 7) / 8;
  for (int y = 0; y < ornament.height; ++y) {
    for (int x = 0; x < ornament.width; ++x) {
      if (ornament.bits[y * stride + x / 8] & (0x80 >> (x % 8))) renderer.drawPixel(left + x, top + y, black);
    }
  }
}

#endif
