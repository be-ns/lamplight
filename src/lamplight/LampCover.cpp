#include "LampCover.h"

#if LAMPLIGHT

#include <GfxRenderer.h>

#include <algorithm>
#include <vector>

#include "LampPen.h"
#include "LampShelf.h"
#include "NightSky.h"
#include "TitleStack.h"

using Align = LampPen::Align;

namespace {
constexpr int MIDDLE = 240;
constexpr LampRect OUTER{30, 30, 420, 740};
constexpr LampRect INNER{37, 37, 406, 726};
constexpr int TEXT_WIDTH = 370;
constexpr int TITLE_TOP = 150;
constexpr int TITLE_BOTTOM = 394;
constexpr int LAMP_Y = 532;
constexpr int FLAME_Y = LAMP_Y - 33;  // in LAMP_205
constexpr int AUTHOR_BASELINE = 700;
constexpr LampType AUTHOR{lamptype::TEXT, 15, EpdFontFamily::ITALIC};

constexpr LampRect SKY{39, 39, 402, 722};  // inside both frames
constexpr int MOON_X = 400;
constexpr int MOON_RADIUS = 17;

LampType titleType(const int points) { return {lamptype::DISPLAY_CUT, static_cast<uint8_t>(points)}; }

// White words with a dark edge, so that they also stand clear where the light ends.
void whiteText(LampPen& pen, const LampType& type, const int baseline, const std::string& text) {
  for (const int dx : {-2, 0, 2}) {
    for (const int dy : {-2, 0, 2}) {
      if (dx != 0 || dy != 0) pen.text(type, MIDDLE + dx, baseline + dy, text, Align::Center, TEXT_WIDTH);
    }
  }
  pen.text(type, MIDDLE, baseline, text, Align::Center, TEXT_WIDTH, false);
}

void drawGlow(const GfxRenderer& renderer, const int centerY) {
  for (int y = -lamplight::Glow::ENDS; y <= lamplight::Glow::ENDS; ++y) {
    for (int x = -lamplight::Glow::ENDS; x <= lamplight::Glow::ENDS; ++x) {
      if (lamplight::Glow::isLit(x, y)) renderer.drawPixel(MIDDLE + x, centerY + y, false);
    }
  }
}

// Black lines on the light. Their white edge keeps the foot of the lamp clear where the light is weak.
void drawLamp(LampPen& pen) {
  constexpr lamplight::SkyPoint EDGE[] = {{3, 0}, {-3, 0}, {0, 3}, {0, -3}, {2, 2}, {-2, 2}, {2, -2}, {-2, -2}};
  for (const lamplight::SkyPoint& by : EDGE) pen.ornament(lamplight::LAMP_205, MIDDLE + by.x, LAMP_Y + by.y, false);
  pen.ornament(lamplight::LAMP_205, MIDDLE, LAMP_Y);
}

void drawMoon(const GfxRenderer& renderer, const int centerY, const float phase) {
  for (int y = -MOON_RADIUS; y <= MOON_RADIUS; ++y) {
    for (int x = -MOON_RADIUS; x <= MOON_RADIUS; ++x) {
      if (x * x + y * y > MOON_RADIUS * MOON_RADIUS + MOON_RADIUS / 2) continue;
      if (lamplight::isMoonLit(phase, x, y, MOON_RADIUS + 1)) renderer.drawPixel(MOON_X + x, centerY + y, false);
    }
  }
}

// The stars of this piece in a field above its title, joined by thin lines.
void drawConstellation(const GfxRenderer& renderer, LampPen& pen, lamplight::SkyDice& dice, const LampRect& field) {
  constexpr float AIR = 9;  // between a star and its lines
  const auto stars = lamplight::constellation(dice, field.w, field.h);
  const auto brightest = static_cast<size_t>(dice.between(1, 4));
  for (size_t i = 0; i < stars.size(); ++i) {
    const int x = field.x + stars[i].x;
    const int y = field.y + stars[i].y;
    pen.star(x, y, i == brightest ? 7 : 4, false);
    if (i + 1 == stars.size()) break;
    const auto dx = static_cast<float>(stars[i + 1].x - stars[i].x);
    const auto dy = static_cast<float>(stars[i + 1].y - stars[i].y);
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length < 3 * AIR) continue;
    const float part = AIR / length;
    const auto at = [&](const float share) {
      return lamplight::SkyPoint{x + static_cast<int>(std::lround(dx * share)),
                                 y + static_cast<int>(std::lround(dy * share))};
    };
    const auto from = at(part);
    const auto to = at(1 - part);
    renderer.drawLine(from.x, from.y, to.x, to.y, false);
  }
}

// Single stars wherever nothing else is.
void scatterStars(LampPen& pen, lamplight::SkyDice& dice, std::vector<LampRect> taken, const bool lamp) {
  constexpr int TRIES = 90;
  constexpr int AIR = 10;
  constexpr int FAR_FROM_LAMP = lamplight::Glow::ENDS + AIR;
  for (int i = 0; i < TRIES; ++i) {
    const int x = dice.between(SKY.x + AIR, SKY.right() - AIR);
    const int y = dice.between(SKY.y + AIR, SKY.bottom() - AIR);
    const int dx = x - MIDDLE;
    const int dy = y - FLAME_Y;
    if (lamp && dx * dx + dy * dy < FAR_FROM_LAMP * FAR_FROM_LAMP) continue;
    const bool hit = std::any_of(taken.begin(), taken.end(), [&](const LampRect& rect) {
      return LampRect{rect.x - AIR, rect.y - AIR, rect.w + 2 * AIR, rect.h + 2 * AIR}.contains(x, y);
    });
    if (hit) continue;
    taken.push_back({x, y, 1, 1});
    if (i % 12 == 0) {
      pen.star(x, y, 4, false);
    } else {
      const int size = i % 3 == 0 ? 2 : 1;
      pen.fill({x, y, size, size}, false);
    }
  }
}
}  // namespace

void lamplight::drawTypesetCover(GfxRenderer& renderer, const std::string& path) {
  LampPiece piece;
  const bool known = !path.empty() && LAMP_SHELF.describe(path, piece) && !piece.title.empty();
  // It is read in the light of the room.
  LAMP_FONTS.useInk(renderer, false);
  renderer.clearScreen();
  LampPen pen(renderer);
  pen.frame(OUTER, 2);
  pen.frame(INNER);
  for (const int x : {34, 445}) {
    for (const int y : {34, 765}) pen.node(x, y, 5);
  }
  pen.fill(SKY);
  lamplight::SkyDice dice(known ? piece.title : "");
  std::vector<LampRect> taken;

  // A magazine is worth naming. "Books" is only a folder.
  const bool named =
      known && piece.source != LampPiece::NO_SOURCE && LAMP_SHELF.sources()[piece.source].kind != SourceKind::Books;
  if (named) {
    const std::string& name = LAMP_SHELF.sources()[piece.source].title;
    pen.label(MIDDLE, 74, name, Align::Center, TEXT_WIDTH, false);
    const int wide = std::min(pen.labelWidth(name), TEXT_WIDTH);
    taken.push_back({MIDDLE - wide / 2, 60, wide, 14});
  }

  const int fieldTop = named ? 92 : 66;
  const LampRect field{72, fieldTop, 280, TITLE_TOP - 14 - fieldTop};
  drawConstellation(renderer, pen, dice, field);
  taken.push_back(field);
  const int moonY = field.y + field.h / 2;
  if (const Day today = LampShelf::today(); today > 0) drawMoon(renderer, moonY, moonPhase(today));
  taken.push_back({MOON_X - MOON_RADIUS, moonY - MOON_RADIUS, 2 * MOON_RADIUS, 2 * MOON_RADIUS});

  const std::string title = known ? LampPen::capitals(piece.title) : "";
  const auto measure = [&pen](const std::string& line, const int points) { return pen.width(titleType(points), line); };
  constexpr int AIR = 24;  // above the author
  auto stacked = stackTitle(title, TEXT_WIDTH, TITLE_BOTTOM - TITLE_TOP, measure);
  // The title matters more than the lamp.
  const bool lamp = stacked.whole;
  if (lamp) {
    drawGlow(renderer, FLAME_Y);
    drawLamp(pen);
  } else {
    stacked = stackTitle(title, TEXT_WIDTH, AUTHOR_BASELINE - 40 - AIR - TITLE_TOP, measure);
  }
  int top = TITLE_TOP;
  for (const StackLine& line : stacked.lines) {
    const int cap = TitleStack::capHeight(line.points);
    whiteText(pen, titleType(line.points), top + cap, line.text);
    const int wide = std::min(measure(line.text, line.points), TEXT_WIDTH);
    taken.push_back({MIDDLE - wide / 2, top, wide, cap});
    top += cap + stacked.gap;
  }
  if (known) {
    whiteText(pen, AUTHOR, AUTHOR_BASELINE, piece.author);
    const int wide = std::min(pen.width(AUTHOR, piece.author), TEXT_WIDTH);
    taken.push_back({MIDDLE - wide / 2, AUTHOR_BASELINE - 20, wide, 28});
  }
  scatterStars(pen, dice, std::move(taken), lamp);
}

#endif
