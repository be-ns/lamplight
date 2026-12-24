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

TEST(LampLight, SteadyLightPulsesFasterAndKeepsTheOrderOfTheSteps) {
  EXPECT_EQ(pwmFor({1, 0}, true), (Pwm{9765, 12, 0, 1}));
  const auto part = [](const uint8_t step) {
    const Pwm p = pwmFor({step, 100}, true);
    return static_cast<double>(p.cool + p.warm) / ((1 << p.bits) - 1);
  };
  for (uint8_t step = 1; step <= LIGHT_STEPS; ++step) EXPECT_GT(part(step), part(step - 1)) << int{step};
  for (uint8_t step = DIM_STEPS + 1; step <= LIGHT_STEPS; ++step)
    EXPECT_EQ(pwmFor({step, 40}, true), pwmFor({step, 40}));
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

TEST(LampLight, LeavingNightByHandKeepsItsColorButNotAsTheChosenOne) {
  LightState s;
  s.setByHand(true, 14, 60);
  s.toggleNight();
  s.setByHand(true, 7, 100);  // one step up from the floor; the color is not touched
  EXPECT_EQ(s.output(), (LightOutput{7, 100}));
  EXPECT_EQ(s.warmth, 60);
  s.setByHand(true, 8, 100);
  EXPECT_EQ(s.output(), (LightOutput{8, 100}));
  EXPECT_EQ(s.warmth, 60);
  // Night and back is still exactly the same light.
  s.toggleNight();
  s.toggleNight();
  EXPECT_EQ(s.output(), (LightOutput{8, 100}));
  // The chosen color returns when the light comes on again.
  s.setByHand(false, 8, 100);
  s.setByHand(true, 8, s.output().warmth);
  EXPECT_EQ(s.output(), (LightOutput{8, 60}));
}

TEST(LampLight, ALevelChosenWhileTheLightIsOffIsTheOneItComesOnWith) {
  LightState s;
  s.setByHand(true, 14, 60);
  s.setByHand(false, 14, 60);
  s.chooseForLater(20, 30);
  EXPECT_EQ(s.output().step, 0);
  EXPECT_EQ(s.dayStep, 20);
  EXPECT_EQ(s.warmth, 30);
  s.setByHand(true, s.dayStep, s.output().warmth);
  EXPECT_EQ(s.output(), (LightOutput{20, 30}));
}

TEST(LampLight, AWarmthMovedWhileTheLightIsOffIsKeptAndTheLightStaysOff) {
  LightState s;
  s.setByHand(true, 14, 60);
  s.setByHand(LightOutput{0, 60});  // the hand turns the light off
  for (const uint8_t warmth : {uint8_t{70}, uint8_t{100}, uint8_t{0}, uint8_t{30}}) {
    s.setByHand(LightOutput{0, warmth});
    EXPECT_EQ(s.output(), (LightOutput{0, warmth}));
    EXPECT_FALSE(s.lightOn);
    EXPECT_FALSE(s.isNight);
    EXPECT_EQ(s.warmth, warmth);
    EXPECT_EQ(s.dayStep, 14);
  }
}

TEST(LampLight, TheLightComesOnWithTheWarmthChosenWhileItWasOff) {
  LightState s;
  s.setByHand(LightOutput{0, 100});
  s.setByHand(LightOutput{12, s.output().warmth});  // a tap on the track of the light
  EXPECT_EQ(s.output(), (LightOutput{12, 100}));
  EXPECT_EQ(s.warmth, 100);
  // Night and back is the same light, in the chosen color.
  s.toggleNight();
  EXPECT_EQ(s.output(), (LightOutput{6, 100}));
  s.toggleNight();
  EXPECT_EQ(s.output(), (LightOutput{12, 100}));
}

TEST(LampLight, NightFromOffKeepsTheWarmthChosenWhileItWasOff) {
  LightState s;
  s.setByHand(LightOutput{0, 30});
  s.toggleNight();
  EXPECT_EQ(s.output(), (LightOutput{6, 100}));  // Night has its own color
  EXPECT_EQ(s.warmth, 30);
  s.toggleNight();
  EXPECT_EQ(s.output(), (LightOutput{0, 30}));
  s.setByHand(LightOutput{14, s.output().warmth});
  EXPECT_EQ(s.output(), (LightOutput{14, 30}));
}

TEST(LampLight, AWarmthMovedAtNightBecomesDayAtTheFloor) {
  LightState s;
  s.setByHand(true, 14, 60);
  s.toggleNight();
  s.setByHand(LightOutput{6, 50});
  EXPECT_FALSE(s.isNight);
  EXPECT_TRUE(s.lightOn);
  EXPECT_EQ(s.output(), (LightOutput{6, 50}));
  EXPECT_EQ(s.warmth, 50);
}

TEST(LampLight, TurningALitLightOffChoosesNoWarmth) {
  // The control shows Night's color, or the one day kept from it. Neither was chosen.
  LightState night;
  night.setByHand(true, 14, 60);
  night.toggleNight();
  night.setByHand(LightOutput{0, 100});
  EXPECT_EQ(night.output(), (LightOutput{0, 60}));

  LightState warmDay;
  warmDay.setByHand(true, 14, 60);
  warmDay.toggleNight();
  warmDay.setByHand(LightOutput{7, 100});
  warmDay.setByHand(LightOutput{0, 100});
  EXPECT_EQ(warmDay.output(), (LightOutput{0, 60}));
  EXPECT_EQ(warmDay.dayStep, 7);
}

TEST(LampLight, CrossPointsControlsChooseNoWarmthForALightThatIsOff) {
  // What they hold can be Night's color from before the light went off.
  LightState s;
  s.setByHand(true, 14, 60);
  s.setByHand(false, 14, 60);
  s.setByHand(false, 14, 100);
  EXPECT_EQ(s.output(), (LightOutput{0, 60}));
}

TEST(LampLight, MovingTheWarmthAfterNightChoosesIt) {
  LightState s;
  s.setByHand(true, 14, 60);
  s.toggleNight();
  s.setByHand(true, 7, 100);
  s.setByHand(true, 7, 90);
  EXPECT_EQ(s.output(), (LightOutput{7, 90}));
  EXPECT_EQ(s.warmth, 90);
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

TEST(LampLight, WhiteOnBlackAtNightEndsWithTheNight) {
  WhiteOnBlack page;
  page.toggle(/*night=*/true);
  EXPECT_TRUE(page.shown(true));
  EXPECT_FALSE(page.shown(false));
  page.toggle(true);
  EXPECT_EQ(page.shown(true), false);
  EXPECT_EQ(page.shown(false), false);
}

TEST(LampLight, WhiteOnBlackChosenByDayIsForAlways) {
  WhiteOnBlack page;
  page.toggle(/*night=*/false);
  EXPECT_TRUE(page.shown(false));
  EXPECT_TRUE(page.shown(true));
}

TEST(LampLight, TheButtonAlwaysChangesThePageThatIsShown) {
  for (const bool always : {false, true}) {
    for (const bool atNight : {false, true}) {
      for (const bool night : {false, true}) {
        WhiteOnBlack page{always, atNight};
        const bool before = page.shown(night);
        page.toggle(night);
        EXPECT_NE(page.shown(night), before) << always << atNight << night;
        if (night) continue;
        EXPECT_EQ(page.atNight, atNight);  // the choice for the night stays as it was
      }
    }
  }
}

TEST(LampLight, GrayLettersWaitForAnAnswerOnBoePanels) {
  for (const int id : {0x40, 0x41, 0x42}) EXPECT_FALSE(grayIsProven(static_cast<uint8_t>(id)));
  for (const int id : {0x00, 0x3F, 0x43, 0x67, 0x68, 0xFF}) EXPECT_TRUE(grayIsProven(static_cast<uint8_t>(id)));
}

TEST(LampLight, ASlowLoopSkipsNoStepOfAFade) {
  for (const uint32_t pass : {1u, 12u, 47u, 900u}) {
    for (const uint8_t target : {uint8_t{1}, uint8_t{24}}) {
      const uint8_t start = target == 1 ? 24 : 1;
      LightFade fade;
      fade.jump({start, 60});
      fade.start({target, 100}, 1000);
      LightOutput shown{start, 60};
      uint32_t now = 1000;
      for (; fade.running() && now < 60000; now += pass) {
        const LightOutput next = oneStepToward(fade.at(now), shown.step);
        EXPECT_LE(std::abs(next.step - shown.step), 1) << pass << " ms at " << now;
        shown = next;
        if (shown == fade.target()) fade.settle(now);
      }
      EXPECT_EQ(shown, (LightOutput{target, 100})) << pass;
    }
  }
}
