#pragma once

#include <Fnv1a.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

#include "Shelf.h"

// The night around the lamp on the lock screen: how its light ends, which stars stand over a
// piece, and tonight's moon. Without hardware.
namespace lamplight {

// Numbers from a title: the same in every build, so a piece always has the same stars.
class SkyDice {
 public:
  explicit SkyDice(const std::string_view title) : state(fnv1a::hash64(title.data(), title.size()) | 1) {}
  int between(const int from, const int to) {  // both included
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return from + static_cast<int>((state >> 32) % static_cast<uint64_t>(to - from + 1));
  }

 private:
  uint64_t state;
};

// How far the moon is from one new moon to the next, 0 to 1. Half is a full moon.
inline float moonPhase(const Day day) {
  constexpr double MONTH = 29.530588853;
  constexpr double NEW_MOON = 10962.76;  // 6 January 2000, 18:14 UTC
  const double months = (static_cast<double>(day) + 0.5 - NEW_MOON) / MONTH;
  return static_cast<float>(months - std::floor(months));
}

// Whether a point of the moon is lit, as seen from the northern half of the world: it grows from the
// right and goes from the left. The point must be on a moon of this radius.
inline bool isMoonLit(const float phase, const int x, const int y, const int radius) {
  const float half = std::sqrt(static_cast<float>(radius * radius - y * y));
  const float edge = std::cos(2.0f * 3.14159265f * phase) * half;
  return phase < 0.5f ? static_cast<float>(x) >= edge : static_cast<float>(x) <= -edge;
}

// The light around the flame: whole up to one distance, gone at the other, and grains between them.
struct Glow {
  static constexpr int WHOLE = 55;
  static constexpr int ENDS = 140;

  static bool isLit(const int x, const int y) {
    const int square = x * x + y * y;
    if (square <= WHOLE * WHOLE) return true;
    if (square >= ENDS * ENDS) return false;
    const float part = (std::sqrt(static_cast<float>(square)) - WHOLE) / (ENDS - WHOLE);
    return 1 - part * part * (3 - 2 * part) > grain(x + ENDS, y + ENDS);
  }

 private:
  // Even noise without a visible pattern (interleaved gradient noise), 0 to 1.
  static float grain(const int x, const int y) {
    const float at = 0.06711056f * static_cast<float>(x) + 0.00583715f * static_cast<float>(y);
    const float far = 52.9829189f * (at - std::floor(at));
    return far - std::floor(far);
  }
};

struct SkyPoint {
  int x = 0;
  int y = 0;
};

// Six stars in a line that wanders across a field of this size.
inline std::array<SkyPoint, 6> constellation(SkyDice& dice, const int width, const int height) {
  std::array<SkyPoint, 6> stars;
  const int step = width / static_cast<int>(stars.size() - 1);
  bool high = dice.between(0, 1) == 0;
  for (size_t i = 0; i < stars.size(); ++i) {
    const int shift = dice.between(-step / 4, step / 4);
    stars[i].x = std::clamp(static_cast<int>(i) * step + shift, 0, width);
    stars[i].y = high ? dice.between(0, height * 2 / 5) : dice.between(height * 3 / 5, height);
    // Now and then two in a row on one side, or every piece would have a zigzag.
    if (dice.between(0, 3) > 0) high = !high;
  }
  return stars;
}

}  // namespace lamplight
