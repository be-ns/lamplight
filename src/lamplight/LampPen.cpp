#include "LampPen.h"

#if LAMPLIGHT

#include <GfxRenderer.h>
#include <Utf8.h>

#include "TitleLines.h"

namespace {
// Room between capitals, in 1/16 px as glyph widths are: 1.6 px.
constexpr int LABEL_TRACKING = 26;

int toPixels(const int sixteenths) { return (sixteenths + 8) / 16; }

int leftOf(const int x, const int width, const LampPen::Align align) {
  if (align == LampPen::Align::Center) return x - width / 2;
  return align == LampPen::Align::Right ? x - width : x;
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
  renderer.drawText(fontId, originX + leftOf(x, measure(shown), align), baseline - renderer.getFontAscenderSize(fontId),
                    shown.c_str(), black, type.style);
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
  const int left = originX + leftOf(x, wide, align);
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
