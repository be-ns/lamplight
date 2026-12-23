#include "LampFonts.h"

#if LAMPLIGHT

#include <Fnv1a.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <iterator>

#include "FontFile.h"
#include "ReaderFontSizes.h"
#include "SdCardFontSystem.h"

namespace {
constexpr const char* FAMILIES[] = {LampFonts::DAY, LampFonts::NIGHT, LampFonts::DISPLAY_CUT};
constexpr size_t MAX_FONT_BYTES = 1024 * 1024;
// Sizes on one screen, with room to spare. Each holds a few KB of glyphs.
constexpr size_t MAX_SIZES = 16;

int idFor(const LampFonts::Face face, const uint8_t points) {
  const uint8_t key[] = {'L', 'A', 'M', 'P', static_cast<uint8_t>(face), points};
  const int id = static_cast<int>(fnv1a::hash(key, sizeof(key)));
  return id != 0 ? id : 1;
}

int builtinFor(const uint8_t points) {
  static constexpr int IDS[] = {NOTOSANS_12_FONT_ID, NOTOSANS_14_FONT_ID, NOTOSANS_16_FONT_ID, NOTOSANS_18_FONT_ID};
  static_assert(std::size(IDS) == std::size(BUILTIN_READER_POINT_SIZES));
  const uint8_t near =
      snapToNearestPointSize(BUILTIN_READER_POINT_SIZES, std::size(BUILTIN_READER_POINT_SIZES), points);
  const uint8_t* at = std::find(std::begin(BUILTIN_READER_POINT_SIZES), std::end(BUILTIN_READER_POINT_SIZES), near);
  return IDS[at - std::begin(BUILTIN_READER_POINT_SIZES)];
}

HalMemory::PsramBuffer readFile(const char* path, size_t& length) {
  HalFile file = Storage.open(path);
  if (!file) return nullptr;
  length = file.size();
  if (length == 0 || length > MAX_FONT_BYTES) return nullptr;
  auto bytes = HalMemory::allocatePsram(length);
  if (!bytes || file.read(bytes.get(), length) != static_cast<int>(length)) return nullptr;
  return bytes;
}
}  // namespace

LampFonts& LampFonts::getInstance() {
  static LampFonts instance;
  return instance;
}

bool LampFonts::loadStep(const CutIndex index) {
  Cut& cut = cuts[index];
  if (cut.done) return false;
  if (index == NIGHT_CUT && !nightHasEveryStyle()) {
    cut.done = true;
    return false;
  }
  const auto* family = sdFontSystem.registry().findFamily(FAMILIES[index]);
  if (family && family->vector && cut.nextFile < family->files.size()) {
    const auto& file = family->files[cut.nextFile++];
    char path[SdCardFontFamilyInfo::PATH_BUFFER_SIZE];
    size_t length = 0;
    const uint8_t role = file.style & 3;
    if (!cut.font) cut.font = makeUniqueNoThrow<TtfEpdFont>();
    if (cut.font && family->filePath(file, path, sizeof(path))) cut.bytes[role] = readFile(path, length);
    cut.damaged = cut.bytes[role] && !lamplight::isWholeFont(cut.bytes[role].get(), length);
    if (cut.bytes[role] && !cut.damaged) {
      cut.font->addResidentSource(role, cut.bytes[role].get(), static_cast<uint32_t>(length));
      return true;
    }
    // Without one style the engine would slant or thicken another, in other widths than
    // the page was laid out with. All styles or none.
    LOG_ERR("LFNT", "Could not read %s%s", path, cut.damaged ? ": damaged" : "");
    drop(cut);
  }
  cut.done = true;
  // Its own size is never drawn; every size is a variant that shares its faces.
  if (cut.font && !cut.font->load(15, /*twoBit=*/true, /*glyphCacheBytes=*/4 * 1024, /*maxGlyphs=*/64)) {
    LOG_ERR("LFNT", "Could not load %s", FAMILIES[index]);
    drop(cut);
  }
  return false;
}

void LampFonts::drop(Cut& cut) {
  cut.font.reset();
  for (auto& bytes : cut.bytes) bytes.reset();
}

bool LampFonts::nightHasEveryStyle() {
  const auto* dayFiles = sdFontSystem.registry().findFamily(DAY);
  const auto* nightFiles = sdFontSystem.registry().findFamily(NIGHT);
  if (!nightFiles) return false;
  const auto inNight = [nightFiles](const SdCardFontFileInfo& file) {
    return std::any_of(nightFiles->files.begin(), nightFiles->files.end(),
                       [&file](const SdCardFontFileInfo& other) { return (other.style & 3) == (file.style & 3); });
  };
  return !dayFiles || std::all_of(dayFiles->files.begin(), dayFiles->files.end(), inNight);
}

TtfEpdFont* LampFonts::load(const CutIndex index) {
  while (loadStep(index)) {
  }
  return cuts[index].font.get();
}

bool LampFonts::preload() {
  for (const CutIndex index : {DAY_CUT, NIGHT_CUT, DISPLAY_INDEX}) {
    if (cuts[index].done) continue;
    loadStep(index);
    return true;
  }
  return false;
}

TtfEpdFont* LampFonts::readerFace() {
  if (night) {
    if (TtfEpdFont* font = load(NIGHT_CUT)) return font;
  }
  return load(DAY_CUT);
}

uint32_t LampFonts::readerKey() {
  if (dayKey != 0) return dayKey;
  const auto* family = sdFontSystem.registry().findFamily(DAY);
  if (!family) return 0;
  // The size and table directory of each file, without reading the glyphs.
  uint32_t hash = fnv1a::OFFSET_BASIS;
  for (const auto& info : family->files) {
    char path[SdCardFontFamilyInfo::PATH_BUFFER_SIZE];
    if (!family->filePath(info, path, sizeof(path))) continue;
    HalFile file = Storage.open(path);
    if (!file) continue;
    const auto size = static_cast<uint32_t>(file.size());
    hash = fnv1a::hash(&info.style, sizeof(info.style), hash);
    hash = fnv1a::hash(&size, sizeof(size), hash);
    uint8_t chunk[64];
    for (int i = 0; i < 6; ++i) {
      const int got = file.read(chunk, sizeof(chunk));
      if (got <= 0) break;
      hash = fnv1a::hash(chunk, static_cast<size_t>(got), hash);
    }
  }
  dayKey = hash | 1u;
  return dayKey;
}

int LampFonts::fontId(GfxRenderer& renderer, const Face face, const uint8_t points) {
  const int id = idFor(face, points);
  if (std::any_of(sizes.begin(), sizes.end(), [id](const Sized& sized) { return sized.id == id; })) return id;

  TtfEpdFont* cut = nullptr;
  if (night) cut = load(NIGHT_CUT);
  if (!cut && face == Face::Display) cut = load(DISPLAY_INDEX);
  if (!cut) cut = load(DAY_CUT);
  if (!cut) return builtinFor(points);

  if (sizes.size() >= MAX_SIZES) {
    renderer.unregisterTtfFont(sizes.front().id);
    renderer.removeFont(sizes.front().id);
    sizes.erase(sizes.begin());
  }
  auto font = makeUniqueNoThrow<TtfEpdFont>();
  if (!font || !font->loadVariantOf(*cut, points)) {
    LOG_ERR("LFNT", "No memory for %u pt", points);
    return builtinFor(points);
  }
  font->build(" ");
  renderer.insertFont(id, font->family());
  renderer.registerTtfFont(id, font.get());
  sizes.push_back({id, std::move(font)});
  return id;
}

void LampFonts::dropSizes(GfxRenderer& renderer) {
  for (const Sized& sized : sizes) {
    renderer.unregisterTtfFont(sized.id);
    renderer.removeFont(sized.id);
  }
  sizes.clear();
}

void LampFonts::useInk(GfxRenderer& renderer, const bool wantNight) {
  if (night == wantNight) return;
  night = wantNight;
  dropSizes(renderer);
  // What failed before may have been a passing lack of memory.
  for (Cut& cut : cuts) {
    if (cut.done && !cut.font && !cut.damaged) {
      cut.done = false;
      cut.nextFile = 0;
    }
  }
  sdFontSystem.reloadLampFont(renderer);
}

void LampFonts::release(GfxRenderer& renderer) {
  dropSizes(renderer);
  for (Cut& cut : cuts) {
    drop(cut);
    cut.nextFile = 0;
    cut.done = cut.damaged = false;
  }
  dayKey = 0;
}

#endif
