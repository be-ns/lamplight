#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "Epub/LampLayout.h"

// One small drawing at the foot of one page of a piece. The title chooses the page and the
// drawing, so that both are always the same.
namespace lamplight {

struct Marginal {
  float place = 0;  // of the page, as a part of the text: never near the start or the end
  uint8_t drawing = 0;
};

// The code point of the three bytes at i, or 0 when they are not one three-byte character.
constexpr uint32_t threeBytesAt(const std::string_view title, const size_t i) {
  if (i + 2 >= title.size()) return 0;
  const auto lead = static_cast<uint8_t>(title[i]);
  const auto middle = static_cast<uint8_t>(title[i + 1]);
  const auto last = static_cast<uint8_t>(title[i + 2]);
  if ((lead & 0xF0) != 0xE0 || (middle & 0xC0) != 0x80 || (last & 0xC0) != 0x80) return 0;
  return (uint32_t{lead & 0x0Fu} << 12) | (uint32_t{middle & 0x3Fu} << 6) | uint32_t{last & 0x3Fu};
}

constexpr Marginal marginalFor(const std::string_view title, const size_t drawings) {
  uint32_t hash = 2166136261u;  // FNV-1a: other than std::hash the same in every build
  for (size_t i = 0; i < title.size(); ++i) {
    // A mark that draws nothing is not in the title the reader sees, so it does not choose the page.
    if (drawsNothing(threeBytesAt(title, i))) {
      i += 2;
      continue;
    }
    hash = (hash ^ static_cast<uint8_t>(title[i])) * 16777619u;
  }
  hash ^= hash >> 15;
  return {0.15f + 0.7f * static_cast<float>((hash >> 8) % 1000) / 1000.0f,
          static_cast<uint8_t>((hash & 0xFF) % drawings)};
}

}  // namespace lamplight
