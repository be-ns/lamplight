#include "LetterFit.h"

#if LAMPLIGHT && CROSSPOINT_VECTOR_FONTS

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>

namespace {

using freeink::font::FtFont;

// FtFont reports glyph boxes in whole pixels, which is the rounding this file has
// to undo. The exact outline stays in FreeType's glyph slot, but the class has no
// accessor for its face. Naming a private member in an explicit instantiation is
// allowed by the language, and it keeps the SDK submodule unmodified.
template <auto Member>
struct FaceOf {
  friend FT_Face faceOf(const FtFont& font) { return static_cast<FT_Face>(font.*Member); }
};
FT_Face faceOf(const FtFont& font);
template struct FaceOf<&FtFont::face_>;

bool load(FtFont& font, const FtFont::HintingMode hinting, const uint32_t glyph, const uint32_t size26_6,
          FtFont::GlyphMetrics& metrics) {
  FtFont::RenderOptions options;
  options.hinting = hinting;
  options.stemDarkening = hinting != FtFont::HintingMode::None;
  font.setRenderOptions(options);
  return font.metricsGlyph26_6(glyph, size26_6, metrics);
}

struct Ink {
  FT_Pos left = 0;
  FT_Pos right = 0;
};

// Left and right edges of the outline in the glyph slot. The control points of
// PostScript curves lie outside the ink and are left out; those fonts keep a real
// point at each extreme.
bool ink(const FtFont& font, Ink& out) {
  const FT_GlyphSlot slot = faceOf(font)->glyph;
  if (slot->format != FT_GLYPH_FORMAT_OUTLINE) return false;
  const FT_Outline& outline = slot->outline;
  bool any = false;
  for (int i = 0; i < outline.n_points; ++i) {
    if (FT_CURVE_TAG(outline.tags[i]) == FT_CURVE_TAG_CUBIC) continue;
    const FT_Pos x = outline.points[i].x;
    out.left = any ? std::min(out.left, x) : x;
    out.right = any ? std::max(out.right, x) : x;
    any = true;
  }
  return any;
}

}  // namespace

bool letterfit::measure(FtFont& face, const uint32_t glyph, const uint32_t size26_6, FtFont::GlyphMetrics& metrics,
                        int& shift) {
  Ink natural;
  Ink hinted;
  shift = 0;
  const bool haveNatural = load(face, FtFont::HintingMode::None, glyph, size26_6, metrics) && ink(face, natural);
  // Always the last load: it leaves the face with the options the glyph cache uses.
  if (!load(face, FtFont::HintingMode::Auto, glyph, size26_6, metrics)) return false;
  if (haveNatural && ink(face, hinted)) {
    shift = letterfit::shift(natural.left, natural.right, hinted.left, hinted.right);
  }
  return true;
}

#endif
