#include "LampQrScreen.h"

#if LAMPLIGHT

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include "ClippingStore.h"
#include "lamplight/LampShelf.h"
#include "util/QrUtils.h"

using Align = LampPen::Align;

namespace {
constexpr int MIDDLE = 240;
// White around the code, at least four squares wide on each side, or a phone does not find it.
constexpr LampRect FIELD{0, 110, 480, 480};
constexpr int CODE_SIZE = 411;  // 97 squares of 4 px, or 137 of 3 px
}  // namespace

std::unique_ptr<LampQrScreen> LampQrScreen::ofPassage(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                      const size_t index) {
  std::string text;
  if (!CLIPPINGS.readClippingText(index, text)) LOG_ERR("LAMP", "Passage %u is not readable", (unsigned)index);
  LampPiece piece;
  LAMP_SHELF.describe(CLIPPINGS.bookPath(), piece);
  std::string source = piece.title;
  const auto add = [&source](const std::string& part) {
    if (!part.empty()) source += (source.empty() ? "" : ", ") + part;
  };
  add(piece.author);
  // A magazine is a source worth naming. "Books" is only a folder.
  if (piece.source != LampPiece::NO_SOURCE &&
      LAMP_SHELF.sources()[piece.source].kind == lamplight::SourceKind::Magazine) {
    add(LAMP_SHELF.sources()[piece.source].title);
  }
  auto screen = makeUniqueNoThrow<LampQrScreen>(renderer, mappedInput, std::move(text), std::move(source));
  if (!screen) LOG_ERR("LAMP", "OOM: QR screen");
  return screen;
}

void LampQrScreen::draw(LampPen& pen) {
  const std::string payload = source.empty() ? passage : passage + "\n\n" + source;
  const bool fits = payload.size() <= most;
  if (fits) {
    const int margin = (FIELD.w - CODE_SIZE) / 2;
    QrUtils::drawQrCode(renderer, Rect{FIELD.x + margin, FIELD.y + margin, CODE_SIZE, CODE_SIZE}, payload);
    // Black on white at Night too. Many phones do not read a white code on black.
    renderer.preserveImagePolarity(FIELD.x, FIELD.y, FIELD.w, FIELD.h);
  }
  const LampType& type = fits ? lamptype::META : lamptype::BODY;
  int baseline = fits ? FIELD.bottom() + 48 : 366;
  for (const std::string& line : pen.lines(type,
                                           fits                 ? source
                                           : most == PAGE_BYTES ? tr(STR_LAMP_PAGE_QR_TOO_LONG)
                                                                : tr(STR_LAMP_QR_TOO_LONG),
                                           WIDTH, fits ? 3 : 5)) {
    pen.text(type, MIDDLE, baseline, line, Align::Center);
    baseline += fits ? 28 : 34;
  }
  pen.text(lamptype::BUTTON, MIDDLE, 756, tr(STR_LAMP_CLOSE), Align::Center, WIDTH);
}

#endif
