#include "LampGrayScreen.h"

#if LAMPLIGHT

#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include "CrossPointSettings.h"
#include "lamplight/LampBoot.h"
#include "lamplight/LampNight.h"

using Align = LampPen::Align;

namespace {
constexpr int MIDDLE = 240;
constexpr int SAMPLE_BASELINE = 336;
constexpr LampRect YES_BUTTON{28, 640, 212, 64};
constexpr LampRect NO_BUTTON{240, 640, 212, 64};

void drawSample(LampPen& pen) {
  pen.text(lamptype::BODY, MIDDLE, SAMPLE_BASELINE, tr(STR_LAMP_GRAY_SAMPLE), Align::Center);
}
}  // namespace

bool LampGrayScreen::takeQuestion() {
  // At Night and in white on black letters have no gray edges to look at.
  if (!lamplight::enabled() || SETTINGS.grayAsked || LAMP_NIGHT.nightInk() || LAMP_NIGHT.whiteOnBlack()) return false;
  SETTINGS.grayAsked = 1;
  const bool wanted = SETTINGS.textAntiAliasing != 0;  // else they were already turned off by hand
  const auto controller = BoardConfig::ACTIVE.displayController;
  const bool ultraChip =
      controller == BoardConfig::DisplayController::UC8179 || controller == BoardConfig::DisplayController::UC8279;
  if (ultraChip && !lamplight::grayIsProven(BoardConfig::ACTIVE.displayControllerVariant)) {
    SETTINGS.textAntiAliasing = 0;
  }
  SETTINGS.saveToFile();
  return wanted;
}

int LampGrayScreen::placeAt(const int x, const int y) const {
  if (YES_BUTTON.contains(x, y)) return YES;
  if (NO_BUTTON.contains(x, y)) return NO;
  return NOWHERE;
}

void LampGrayScreen::open(const int place) {
  SETTINGS.textAntiAliasing = place == YES ? 1 : 0;
  SETTINGS.saveToFile();
  finish();
}

void LampGrayScreen::draw(LampPen& pen) {
  pen.ornament(lamplight::LAMP_73, MIDDLE, 200);
  drawSample(pen);
  pen.across(MIDDLE - 48, MIDDLE + 48, 372);
  int baseline = 426;
  for (const std::string& line : pen.lines(lamptype::BODY, tr(STR_LAMP_GRAY_CHECK), WIDTH, 3)) {
    pen.text(lamptype::BODY, MIDDLE, baseline, line, Align::Center);
    baseline += 34;
  }
  pen.frame({LEFT, YES_BUTTON.y, WIDTH, YES_BUTTON.h});
  pen.down(NO_BUTTON.x, NO_BUTTON.y, NO_BUTTON.bottom());
  constexpr int BASELINE = 681;
  pen.text(lamptype::BUTTON, YES_BUTTON.x + YES_BUTTON.w / 2, BASELINE, tr(STR_YES), Align::Center);
  pen.text(lamptype::BUTTON, NO_BUTTON.x + NO_BUTTON.w / 2, BASELINE, tr(STR_NO), Align::Center);
  pen.text(lamptype::META, MIDDLE, 764, tr(STR_LAMP_CHANGE_LATER), Align::Center, WIDTH);
}

void LampGrayScreen::render(RenderLock&& lock) {
  LampScreen::render(std::move(lock));
  // The gray pass of a book page, for the one line.
  if (!renderer.grayscaleCapabilities().supported() || !renderer.storeBwBuffer()) return;
  LampPen pen(renderer);
  for (const auto plane : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
    renderer.clearScreen(0x00);
    renderer.setRenderMode(plane);
    drawSample(pen);
    if (plane == GfxRenderer::GRAYSCALE_LSB) {
      renderer.copyGrayscaleLsbBuffers();
    } else {
      renderer.copyGrayscaleMsbBuffers();
    }
  }
  renderer.displayGrayBuffer();
  renderer.setRenderMode(GfxRenderer::BW);
  renderer.restoreBwBuffer();
}

#endif
