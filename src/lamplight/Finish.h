#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

// The rules of the Finish screen, without hardware.
namespace lamplight {

// Which passages were kept last, newest first. `timeOf(index)` is 0 when the clock was not
// set; that passage counts as kept with the one before it, because new ones go to the end.
template <typename TimeOf>
std::vector<size_t> newestPassages(const size_t count, const size_t most, TimeOf&& timeOf) {
  struct Kept {
    uint32_t time;
    size_t index;
  };
  std::vector<Kept> newest;
  uint32_t latest = 0;
  for (size_t i = 0; i < count; ++i) {
    const uint32_t time = timeOf(i);
    const Kept kept{time > 0 ? time : latest, i};
    latest = std::max(latest, kept.time);
    const auto place = std::find_if(newest.begin(), newest.end(), [&](const Kept& k) { return k.time <= kept.time; });
    newest.insert(place, kept);
    if (newest.size() > most) newest.pop_back();
  }
  std::vector<size_t> indices;
  for (const Kept& kept : newest) indices.push_back(kept.index);
  return indices;
}

// The parts of the screen, in px. What is above the next piece moves down to the middle of
// its room when a part is missing.
struct FinishLayout {
  static constexpr int RULE = 49;      // the foot of the double rule
  static constexpr int HEAD_TOP = 77;  // the capitals of the heading
  static constexpr int HEAD_BOTTOM = 240;
  static constexpr int NEXT_TOP = 484;
  static constexpr int CLOSE_TOP = 716;

  // `keptBottom` is the last line of the passages, or 0 without any.
  static constexpr int shift(const int keptBottom, const bool hasNext) {
    if (keptBottom > 0 && hasNext) return 0;
    const int bottom = keptBottom > 0 ? keptBottom : HEAD_BOTTOM;
    return (RULE + (hasNext ? NEXT_TOP : CLOSE_TOP) - HEAD_TOP - bottom) / 2;
  }
};

}  // namespace lamplight
