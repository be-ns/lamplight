#pragma once

#include <algorithm>
#include <cstdint>

// The light's rules, without hardware: steps to PWM, the off/day/night states
// and fades. docs/lamplight/spec.md, "Light".
namespace lamplight {

constexpr uint8_t LIGHT_STEPS = 24;
constexpr uint8_t DIM_STEPS = 8;  // warm light only, on the finer 13-bit timer

struct Pwm {
  uint32_t hz;
  uint8_t bits;
  uint16_t cool;
  uint16_t warm;
  bool operator==(const Pwm&) const = default;
};

struct LightOutput {
  uint8_t step = 0;    // 0 = off
  uint8_t warmth = 0;  // 0 = cool, 100 = warm
  bool operator==(const LightOutput&) const = default;
};

// `steady` makes the dim steps pulse twice as fast, for eyes that see the slower one
// flicker. The dimmest step is then twice as bright.
constexpr Pwm pwmFor(const LightOutput& out, const bool steady = false) {
  constexpr uint16_t DIM[DIM_STEPS] = {1, 2, 3, 4, 6, 9, 13, 19};
  constexpr uint16_t DIM_STEADY[DIM_STEPS] = {1, 2, 3, 4, 5, 6, 8, 10};
  constexpr uint16_t BRIGHT[LIGHT_STEPS - DIM_STEPS] = {3,  4,  6,   9,   14,  20,  30,  45,
                                                        66, 98, 145, 215, 318, 470, 695, 1023};
  const uint8_t step = std::min(out.step, LIGHT_STEPS);
  if (step == 0) return {4882, 13, 0, 0};
  if (step <= DIM_STEPS && steady) return {9765, 12, 0, DIM_STEADY[step - 1]};
  if (step <= DIM_STEPS) return {4882, 13, 0, DIM[step - 1]};
  const uint16_t total = BRIGHT[step - DIM_STEPS - 1];
  const auto warm = static_cast<uint16_t>((total * std::min<uint32_t>(out.warmth, 100) + 50) / 100);
  return {25000, 10, static_cast<uint16_t>(total - warm), warm};
}

// CrossPoint's screens speak percent. Every step survives the round trip.
constexpr uint8_t percentFor(const uint8_t step) {
  return static_cast<uint8_t>((std::min(step, LIGHT_STEPS) * 100 + LIGHT_STEPS / 2) / LIGHT_STEPS);
}
constexpr uint8_t stepFor(const uint8_t percent) {
  return static_cast<uint8_t>(std::clamp((percent * LIGHT_STEPS + 50) / 100, 1, static_cast<int>(LIGHT_STEPS)));
}

// White on black: always (CrossPoint's switch), or only while Night is on.
struct WhiteOnBlack {
  bool always = false;
  bool atNight = false;

  constexpr bool shown(const bool night) const { return always || (night && atNight); }
  // The button changes the page in front of the reader. Chosen at Night, it stays a choice for the night.
  constexpr void toggle(const bool night) {
    const bool on = !shown(night);
    if (night) atNight = on;
    if (!night || !on) always = on;
  }
};

// The gray levels of the BOE panels are not proven yet: letters start without gray edges on them.
constexpr bool grayIsProven(const uint8_t panelId) { return panelId < 0x40 || panelId > 0x42; }

struct LightState {
  bool lightOn = false;
  uint8_t dayStep = 14;
  uint8_t warmth = 60;
  uint8_t nightFloorStep = 6;
  bool isNight = false;
  bool returnLightOn = false;  // what Night goes back to
  bool steady = false;         // see pwmFor
  bool floorAsked = false;     // the reader was once asked for the lowest light
  // Day began by changing the light at Night. It keeps Night's color until the light goes off, but
  // the reader did not choose that color, so `warmth` keeps the chosen one. Never saved.
  bool staysWarm = false;
  bool operator==(const LightState&) const = default;

  void toggleNight() {
    if (isNight) {
      lightOn = returnLightOn;
    } else {
      returnLightOn = lightOn;
    }
    isNight = !isNight;
  }

  // A change by hand always means day, at the value the hand chose. What it did not move stays as it
  // is. Turning the light off chooses no value, so the day light keeps its own. That holds for a
  // light that is off already: CrossPoint's controls come this way, and what they hold for a light
  // that is off can still be Night's color.
  void setByHand(const bool on, const uint8_t step, const uint8_t newWarmth) {
    const bool warmthMoved = newWarmth != output().warmth;
    staysWarm = on && !warmthMoved && (isNight || staysWarm);
    isNight = false;
    lightOn = on;
    if (!on) return;
    dayStep = std::clamp<uint8_t>(step, 1, LIGHT_STEPS);
    if (warmthMoved) warmth = std::min<uint8_t>(newWarmth, 100);
  }

  // A level chosen while the light is off, with no light to show it: the one it comes on with.
  void chooseForLater(const uint8_t step, const uint8_t newWarmth) {
    dayStep = std::clamp<uint8_t>(step, 1, LIGHT_STEPS);
    warmth = std::min<uint8_t>(newWarmth, 100);
    staysWarm = false;
  }

  // A change by hand on a control that shows the light itself, as the light sheet does: `shown` is
  // what it shows now. Off before and after, only the warmth can have moved. No light shows it, so
  // the light stays off and the warmth is the one for later.
  void setByHand(const LightOutput& shown) {
    if (shown.step == 0 && output().step == 0) {
      chooseForLater(dayStep, shown.warmth);
    } else {
      setByHand(shown.step > 0, shown.step, shown.warmth);
    }
  }

  LightOutput output() const {
    if (isNight) return {nightFloorStep, 100};
    if (!lightOn) return {0, warmth};
    return {dayStep, staysWarm ? uint8_t{100} : warmth};
  }

  // Values from the card may be damaged.
  void clamp() {
    dayStep = std::clamp<uint8_t>(dayStep, 1, LIGHT_STEPS);
    nightFloorStep = std::clamp<uint8_t>(nightFloorStep, 1, LIGHT_STEPS);
    warmth = std::min<uint8_t>(warmth, 100);
  }
};

// A pass of the main loop can take longer than a step of a fade. The light then goes on from where
// it is, one step in each pass, and never jumps.
constexpr LightOutput oneStepToward(LightOutput target, const uint8_t step) {
  target.step = static_cast<uint8_t>(std::clamp<int>(target.step, step - 1, step + 1));
  return target;
}

class LightFade {
 public:
  static constexpr uint32_t DOWN_MS = 200;
  static constexpr uint32_t UP_MS = 600;

  void jump(const LightOutput& target) { from = to = target; }

  void start(const LightOutput& target, const uint32_t now) {
    from = at(now);
    to = target;
    // Off has no color, so a fade in or out keeps the lit end's color.
    if (from.step == 0) from.warmth = to.warmth;
    if (to.step == 0) to.warmth = from.warmth;
    startedAt = now;
    duration = to.step > from.step ? UP_MS : DOWN_MS;
  }

  LightOutput at(const uint32_t now) const {
    if (from == to || now - startedAt >= duration) return to;
    const auto elapsed = static_cast<int32_t>(now - startedAt);
    const auto part = [&](const uint8_t a, const uint8_t b) { return (b - a) * elapsed; };
    const auto ms = static_cast<int32_t>(duration);
    // Steps round away from the start, so even a one-step fade shows at once.
    const int32_t steps = part(from.step, to.step);
    const int32_t rounded = (steps + (steps > 0 ? ms - 1 : 1 - ms)) / ms;
    return {static_cast<uint8_t>(from.step + rounded),
            static_cast<uint8_t>(from.warmth + part(from.warmth, to.warmth) / ms)};
  }

  bool running() const { return from != to; }

  // Call often: a finished fade is forgotten, so it can't replay when millis() wraps.
  bool settle(const uint32_t now) {
    if (now - startedAt >= duration) from = to;
    return from == to;
  }
  const LightOutput& target() const { return to; }

 private:
  LightOutput from;
  LightOutput to;
  uint32_t startedAt = 0;
  uint32_t duration = 0;
};

// Three crashes in a row turn Lamplight off until a minute of normal use.
struct SafeMode {
  static constexpr uint8_t CRASH_LIMIT = 3;
  static constexpr uint32_t HEALTHY_MS = 60000;

  static constexpr uint8_t countAtBoot(const uint8_t saved, const bool crashed) {
    return crashed && saved < CRASH_LIMIT ? saved + 1 : std::min(saved, CRASH_LIMIT);
  }
  static constexpr bool lamplightAllowed(const uint8_t count) { return count < CRASH_LIMIT; }
};

}  // namespace lamplight
