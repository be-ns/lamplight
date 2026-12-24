// Notes what the firmware writes on the frame, for layout checks. The linker
// sends the renderer's text calls through here (--wrap in CMakeLists.txt).
#include <GfxRenderer.h>
#include <Utf8.h>

#include "FontCacheManager.h"
#include "sim.h"

using Style = EpdFontFamily::Style;
using Direction = BidiUtils::BidiBaseDir;

namespace {

struct Drawn {
  int x, baseline, font, drawnFont, style, scale;
  bool black;
  std::string text;
};
std::vector<Drawn> frame;

void add(Drawn d) {
  // Text repainted in place, such as a row whose highlight moved, counts once.
  for (Drawn& old : frame) {
    if (old.x == d.x && old.baseline == d.baseline && old.font == d.font && old.style == d.style &&
        old.text == d.text) {
      old = std::move(d);
      return;
    }
  }
  frame.push_back(std::move(d));
}

// The gray passes draw a page again, and a font scan only pretends to draw.
bool drawing(const GfxRenderer& r) {
  return r.renderMode == GfxRenderer::BW && !(r.fontCacheManager_ && r.fontCacheManager_->isScanning());
}

void addText(const GfxRenderer& r, int font, int x, int y, const char* text, bool black, Style style) {
  if (!text || !*text || !drawing(r)) return;
  // As in GfxRenderer::drawVisualText.
  const int drawnFont = r.resolveTextFontId(font, text, style);
  int baseline = y + r.getFontAscenderSize(drawnFont);
  if (drawnFont != font) baseline += (r.getLineHeight(font) - r.getLineHeight(drawnFont)) / 2;
  add({x, baseline, font, drawnFont, style, 256, black, text});
}

}  // namespace

std::string sim::drawnText() {
  std::string out;
  for (const Drawn& d : frame) {
    char line[160];
    snprintf(line, sizeof(line), "{\"x\":%d,\"baseline\":%d,\"font\":%d,\"style\":%d,\"black\":%s", d.x, d.baseline,
             d.font, d.style, d.black ? "true" : "false");
    out += line;
    if (d.drawnFont != d.font) out += ",\"drawn_font\":" + std::to_string(d.drawnFont);
    if (d.scale != 256) out += ",\"scale\":" + std::to_string(d.scale);
    out += ",\"text\":" + jsonString(d.text) + "}\n";
  }
  return out;
}

// Weak: a firmware without one of these still links.
extern "C" {

__attribute__((weak)) void __real__ZNK11GfxRenderer11clearScreenEh(const GfxRenderer*, uint8_t);
void __wrap__ZNK11GfxRenderer11clearScreenEh(const GfxRenderer* r, uint8_t color) {
  if (color == 0xFF && r->renderMode == GfxRenderer::BW) frame.clear();  // 0 prepares a gray plane
  __real__ZNK11GfxRenderer11clearScreenEh(r, color);
}

__attribute__((weak)) void __real__ZNK11GfxRenderer8drawTextEiiiPKcbN13EpdFontFamily5StyleEN9BidiUtils11BidiBaseDirEa(
    const GfxRenderer*, int, int, int, const char*, bool, Style, Direction, int8_t);
void __wrap__ZNK11GfxRenderer8drawTextEiiiPKcbN13EpdFontFamily5StyleEN9BidiUtils11BidiBaseDirEa(
    const GfxRenderer* r, int font, int x, int y, const char* text, bool black, Style style, Direction direction,
    int8_t tracking) {
  addText(*r, font, x, y, text, black, style);
  __real__ZNK11GfxRenderer8drawTextEiiiPKcbN13EpdFontFamily5StyleEN9BidiUtils11BidiBaseDirEa(
      r, font, x, y, text, black, style, direction, tracking);
}

__attribute__((weak)) void
__real__ZNK11GfxRenderer8drawTextEiiiRKNS_11LaidOutTextEbN13EpdFontFamily5StyleEN9BidiUtils11BidiBaseDirEa(
    const GfxRenderer*, int, int, int, const GfxRenderer::LaidOutText&, bool, Style, Direction, int8_t);
void __wrap__ZNK11GfxRenderer8drawTextEiiiRKNS_11LaidOutTextEbN13EpdFontFamily5StyleEN9BidiUtils11BidiBaseDirEa(
    const GfxRenderer* r, int font, int x, int y, const GfxRenderer::LaidOutText& text, bool black, Style style,
    Direction direction, int8_t tracking) {
  addText(*r, font, x, y, text.text, black, style);
  __real__ZNK11GfxRenderer8drawTextEiiiRKNS_11LaidOutTextEbN13EpdFontFamily5StyleEN9BidiUtils11BidiBaseDirEa(
      r, font, x, y, text, black, style, direction, tracking);
}

// Its own call of drawText stays inside GfxRenderer.cpp, out of the linker's sight.
__attribute__((weak)) void
__real__ZNK11GfxRenderer16drawCenteredTextEiiPKcbN13EpdFontFamily5StyleEN9BidiUtils11BidiBaseDirE(const GfxRenderer*,
                                                                                                  int, int, const char*,
                                                                                                  bool, Style,
                                                                                                  Direction);
void __wrap__ZNK11GfxRenderer16drawCenteredTextEiiPKcbN13EpdFontFamily5StyleEN9BidiUtils11BidiBaseDirE(
    const GfxRenderer* r, int font, int y, const char* text, bool black, Style style, Direction direction) {
  if (text && *text) {
    const int x = (r->getScreenWidth() - r->getTextWidth(font, text, style, direction)) / 2;
    addText(*r, font, x, y, text, black, style);
  }
  __real__ZNK11GfxRenderer16drawCenteredTextEiiPKcbN13EpdFontFamily5StyleEN9BidiUtils11BidiBaseDirE(
      r, font, y, text, black, style, direction);
}

// Drop caps.
__attribute__((weak)) int __real__ZNK11GfxRenderer19drawScaledCodepointEijN13EpdFontFamily5StyleEiii(const GfxRenderer*,
                                                                                                     int, uint32_t,
                                                                                                     Style, int, int,
                                                                                                     int);
int __wrap__ZNK11GfxRenderer19drawScaledCodepointEijN13EpdFontFamily5StyleEiii(const GfxRenderer* r, int font,
                                                                               uint32_t codepoint, Style style, int x,
                                                                               int baseline, int scale) {
  if (drawing(*r)) {
    std::string text;
    utf8AppendCodepoint(codepoint, text);
    add({x, baseline, font, font, style, scale, true, text});
  }
  return __real__ZNK11GfxRenderer19drawScaledCodepointEijN13EpdFontFamily5StyleEiii(r, font, codepoint, style, x,
                                                                                    baseline, scale);
}

}  // extern "C"
