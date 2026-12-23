#pragma once

#if LAMPLIGHT

#include <EpdFontFamily.h>
#include <Epub/LampLayout.h>
#include <HalMemory.h>
#include <TtfEpdFont.h>

#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

class GfxRenderer;

// The Lamplight typefaces, read whole from /.fonts into PSRAM.
// Day and Night are one design in two weights with the same letter widths. At
// night the heavier one takes over the same font ids, so nothing is laid out again.
// Everything here runs under RenderLock, or in setup() before the render task starts.
class LampFonts {
 public:
  static constexpr const char* DAY = "LamplightDay";
  static constexpr const char* NIGHT = "LamplightNight";
  static constexpr const char* DISPLAY_CUT = "LamplightDisplay";

  enum class Face : uint8_t { Text, Display };

  static LampFonts& getInstance();
  LampFonts(const LampFonts&) = delete;
  LampFonts& operator=(const LampFonts&) = delete;

  // Swaps the ink when the light went to or from night. Called before every draw.
  void useInk(GfxRenderer& renderer, bool night);
  bool nightInk() const { return night; }

  // The font for interface text at this size, loaded on first use. CrossPoint's
  // Noto Sans in the nearest size when the card has no Lamplight fonts.
  int fontId(GfxRenderer& renderer, Face face, uint8_t points);

  // The reader's font: true when `family` is the Lamplight text face, which then
  // comes from here in the right ink instead of from its own files.
  static bool isReaderFamily(std::string_view family) { return lamplight::layoutOn && family == DAY; }
  // Null when the card lacks the files or memory ran out.
  TtfEpdFont* readerFace();
  // Read from their files instead, the reader's fonts would have the same holes.
  bool readerFilesDamaged() const { return cuts[DAY_CUT].damaged; }
  // Changes when the font files change, and not with the ink.
  uint32_t readerKey();

  // Reads one more font file if one is still missing, so that the first change of
  // ink does not wait for the card. False when there is nothing left to read.
  bool preload();
  bool isLoaded() const { return cuts[DAY_CUT].done && cuts[NIGHT_CUT].done && cuts[DISPLAY_INDEX].done; }
  // Forgets all fonts, after the files on the card may have changed.
  void release(GfxRenderer& renderer);

 private:
  LampFonts() = default;

  enum CutIndex : uint8_t { DAY_CUT, NIGHT_CUT, DISPLAY_INDEX, CUT_COUNT };

  struct Cut {
    HalMemory::PsramBuffer bytes[4];
    std::unique_ptr<TtfEpdFont> font;
    uint8_t nextFile = 0;
    bool done = false;
    bool damaged = false;  // a file on the card, so another try is no use
  };

  struct Sized {
    int id;
    std::unique_ptr<TtfEpdFont> font;
  };

  // One step of loading a cut. False once it is done, with or without success.
  bool loadStep(CutIndex index);
  TtfEpdFont* load(CutIndex index);
  static void drop(Cut& cut);
  // Else the day cut stays: words would run into each other in a style that is missing.
  static bool nightHasEveryStyle();
  void dropSizes(GfxRenderer& renderer);

  Cut cuts[CUT_COUNT];
  std::vector<Sized> sizes;
  uint32_t dayKey = 0;
  bool night = false;
};

#define LAMP_FONTS LampFonts::getInstance()

#endif
