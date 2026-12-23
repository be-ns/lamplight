#include <gtest/gtest.h>

#include "lamplight/LampLight.h"

using namespace lamplight;

namespace {
double fraction(const LightOutput& out) {
  const Pwm p = pwmFor(out);
  return static_cast<double>(p.cool + p.warm) / (1u << p.bits);
}
}  // namespace

TEST(LampLight, EveryStepIsBrighterThanTheLastAtEveryWarmth) {
  for (int warmth = 0; warmth <= 100; ++warmth) {
    for (uint8_t step = 1; step <= LIGHT_STEPS; ++step) {
      EXPECT_GT(fraction({step, static_cast<uint8_t>(warmth)}), fraction({static_cast<uint8_t>(step - 1), 0}));
    }
  }
}

TEST(LampLight, DimStepsAreWarmOnlyAndNeverSlowerThan3000Hz) {
  EXPECT_EQ(pwmFor({1, 0}), (Pwm{4882, 13, 0, 1}));
  EXPECT_EQ(pwmFor({8, 0}), (Pwm{4882, 13, 0, 19}));
  EXPECT_EQ(pwmFor({24, 100}), (Pwm{25000, 10, 0, 1023}));
  EXPECT_EQ(pwmFor({24, 0}), (Pwm{25000, 10, 1023, 0}));
  for (uint8_t step = 0; step <= LIGHT_STEPS; ++step) EXPECT_GE(pwmFor({step, 50}).hz, 3000u);
}

TEST(LampLight, PercentRoundTripKeepsTheStep) {
  for (uint8_t step = 1; step <= LIGHT_STEPS; ++step) EXPECT_EQ(stepFor(percentFor(step)), step);
  EXPECT_EQ(stepFor(0), 1);
  EXPECT_EQ(stepFor(100), LIGHT_STEPS);
}

TEST(LampLight, NightReturnsToWhatItLeft) {
  for (const bool on : {false, true}) {
    LightState s;
    s.lightOn = on;
    const LightOutput before = s.output();
    s.toggleNight();
    EXPECT_EQ(s.output(), (LightOutput{6, 100}));
    s.toggleNight();
    EXPECT_EQ(s.output(), before);
  }
}

TEST(LampLight, ChangeByHandAtNightBecomesDayAtThatValue) {
  LightState s;
  s.toggleNight();
  s.setByHand(true, 9, 80);
  EXPECT_FALSE(s.isNight);
  EXPECT_EQ(s.output(), (LightOutput{9, 80}));
  s.toggleNight();
  s.toggleNight();
  EXPECT_EQ(s.output(), (LightOutput{9, 80}));
}

TEST(LampLight, TurningTheLightOffAtNightKeepsTheDayLight) {
  LightState s;
  s.setByHand(true, 14, 60);
  s.toggleNight();
  s.setByHand(false, 6, 100);
  EXPECT_EQ(s.output().step, 0);
  s.lightOn = true;
  EXPECT_EQ(s.output(), (LightOutput{14, 60}));
}

TEST(LampLight, EveryFadeShowsOnItsFirstPass) {
  for (int a = 0; a <= LIGHT_STEPS; ++a) {
    for (int b = 0; b <= LIGHT_STEPS; ++b) {
      if (a == b) continue;
      LightFade fade;
      fade.jump({static_cast<uint8_t>(a), 100});
      fade.start({static_cast<uint8_t>(b), 100}, 0);
      EXPECT_NE(fade.at(10).step, a) << a << " to " << b;
    }
  }
}

TEST(LampLight, DamagedValuesAreClamped) {
  LightState s;
  s.dayStep = 200;
  s.nightFloorStep = 0;
  s.warmth = 255;
  s.clamp();
  EXPECT_EQ(s.dayStep, LIGHT_STEPS);
  EXPECT_EQ(s.nightFloorStep, 1);
  EXPECT_EQ(s.warmth, 100);
}

TEST(LampLight, FadesNeverReverseOrOvershoot) {
  for (int a = 0; a <= LIGHT_STEPS; ++a) {
    for (int b = 0; b <= LIGHT_STEPS; ++b) {
      LightFade fade;
      fade.jump({static_cast<uint8_t>(a), 60});
      const uint32_t start = UINT32_MAX - 50;  // across the millis() wrap
      fade.start({static_cast<uint8_t>(b), 100}, start);
      double last = fraction({static_cast<uint8_t>(a), 60});
      for (uint32_t t = 0; t <= 700; t += 5) {
        const double now = fraction(fade.at(start + t));
        if (b > a) {
          EXPECT_GE(now, last);
        } else {
          EXPECT_LE(now, last);
        }
        last = now;
      }
      EXPECT_TRUE(fade.settle(start + (b > a ? LightFade::UP_MS : LightFade::DOWN_MS)));
      EXPECT_EQ(fade.at(start + 700).step, b);
    }
  }
}

TEST(LampLight, TapDuringAFadeContinuesFromTheCurrentLight) {
  LightFade fade;
  fade.jump({14, 60});
  fade.start({6, 100}, 1000);
  const LightOutput middle = fade.at(1100);
  fade.start({14, 60}, 1100);
  EXPECT_EQ(fade.at(1100), middle);
  EXPECT_EQ(fade.at(1700), (LightOutput{14, 60}));
}

TEST(LampLight, FinishedFadeDoesNotReplayWhenTheClockWraps) {
  LightFade fade;
  fade.jump({14, 60});
  fade.start({6, 100}, 1000);
  EXPECT_FALSE(fade.settle(1100));
  EXPECT_TRUE(fade.settle(1200));
  EXPECT_EQ(fade.at(1000), (LightOutput{6, 100}));  // the same millis(), 49.7 days later
}

TEST(SafeMode, ThirdCrashInARowTurnsLamplightOff) {
  uint8_t count = 0;
  for (int i = 0; i < 2; ++i) count = SafeMode::countAtBoot(count, true);
  EXPECT_TRUE(SafeMode::lamplightAllowed(count));
  count = SafeMode::countAtBoot(count, false);  // an ordinary wake neither counts nor clears
  count = SafeMode::countAtBoot(count, true);
  EXPECT_FALSE(SafeMode::lamplightAllowed(count));
  EXPECT_FALSE(SafeMode::lamplightAllowed(SafeMode::countAtBoot(count, true)));
  EXPECT_FALSE(SafeMode::lamplightAllowed(SafeMode::countAtBoot(255, false)));
}
