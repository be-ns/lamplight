#include <gtest/gtest.h>

#include <Serialization/LampSaves.h>

using lamplight::saves::news;
using lamplight::saves::Notice;
using lamplight::saves::report;
using lamplight::saves::said;

namespace {
constexpr unsigned long TIME = Notice::SHOWN_MS;

class Saves : public testing::Test {
 protected:
  // Each test starts as after a restart: nothing failed, nothing told.
  void SetUp() override { report(true); }
};
}  // namespace

TEST_F(Saves, NothingToSayWhileSavesWork) {
  EXPECT_TRUE(report(true));
  EXPECT_FALSE(news());
}

TEST_F(Saves, TheFirstFailedSaveIsNewsOnce) {
  EXPECT_FALSE(report(false));
  EXPECT_TRUE(news());
  EXPECT_FALSE(news());
  report(false);
  report(false);
  EXPECT_FALSE(news()) << "the same card that is still full is not news";
}

TEST_F(Saves, NewsAgainOnlyAfterASaveThatWorked) {
  report(false);
  EXPECT_TRUE(news());
  report(true);
  EXPECT_FALSE(news()) << "with room again there is nothing to say";
  report(false);
  EXPECT_TRUE(news());
}

TEST_F(Saves, AFailureThatNobodySawYetIsForgottenWhenSavesWorkAgain) {
  report(false);
  report(true);
  EXPECT_FALSE(news());
}

TEST_F(Saves, AScreenThatSaidItItselfLeavesNoNews) {
  report(false);
  said();
  EXPECT_FALSE(news());
  report(true);
  report(false);
  EXPECT_TRUE(news()) << "the next failure after a save that worked is news again";
}

TEST_F(Saves, SayingItWithoutAFailedSaveHidesNothing) {
  said();
  report(false);
  EXPECT_TRUE(news());
}

TEST_F(Saves, ANoticeIsWantedOnceAndTimedFromTheGlass) {
  Notice notice;
  EXPECT_FALSE(notice.look());
  EXPECT_FALSE(notice.draws(true, 0));
  report(false);
  EXPECT_TRUE(notice.look());
  EXPECT_FALSE(notice.look()) << "one redraw is enough";
  EXPECT_FALSE(notice.over(1'000'000)) << "not over before it was on the glass, however slow the card is";
  EXPECT_FALSE(notice.showing());
  EXPECT_TRUE(notice.draws(true, 19'500));
  notice.shown(20'000);
  EXPECT_TRUE(notice.showing());
  EXPECT_FALSE(notice.over(20'000 + TIME - 1));
  EXPECT_TRUE(notice.draws(true, 21'500)) << "the screen was drawn again in between";
  notice.shown(22'000);
  EXPECT_FALSE(notice.over(20'000 + TIME - 1)) << "and that does not start its time again";
  EXPECT_TRUE(notice.over(20'000 + TIME));
  EXPECT_FALSE(notice.over(20'000 + TIME)) << "one redraw is enough";
  EXPECT_FALSE(notice.draws(true, 20'000 + TIME));
  EXPECT_FALSE(notice.showing());
  report(false);
  EXPECT_FALSE(notice.look()) << "said once";
}

TEST_F(Saves, ANoticeThatHadItsTimeIsNotDrawnAgain) {
  Notice notice;
  report(false);
  notice.look();
  EXPECT_TRUE(notice.draws(true, 0));
  notice.shown(500);
  // The main loop did not look yet. The next frame is already without the words.
  EXPECT_FALSE(notice.draws(true, 500 + TIME));
  EXPECT_FALSE(notice.over(500 + TIME));
}

TEST_F(Saves, ANoticeWaitsWhileSomethingElseIsSaid) {
  Notice notice;
  report(false);
  notice.look();
  EXPECT_FALSE(notice.draws(false, 0));
  EXPECT_TRUE(notice.draws(true, 500));
  notice.shown(1000);
  EXPECT_FALSE(notice.draws(false, 2000));
  EXPECT_FALSE(notice.over(1000 + TIME)) << "it is not on the glass";
  EXPECT_TRUE(notice.draws(true, 8500));
  notice.shown(9000);
  EXPECT_FALSE(notice.over(9000 + TIME - 1)) << "it gets its whole time";
  EXPECT_TRUE(notice.over(9000 + TIME));
}

TEST_F(Saves, ANoticeThatWasSeenIsGone) {
  Notice notice;
  report(false);
  notice.look();
  notice.draws(true, 0);
  notice.shown(500);
  notice.seen();
  EXPECT_FALSE(notice.showing());
  EXPECT_FALSE(notice.draws(true, 600));
  EXPECT_FALSE(notice.over(500 + TIME));
  EXPECT_FALSE(notice.look());
}

TEST_F(Saves, AFrameOnItsWayDecidesByItself) {
  Notice notice;
  report(false);
  notice.look();
  notice.draws(true, 0);
  notice.shown(500);
  // Another screen was in front for a while. Coming back draws the page anyway.
  notice.frame();
  EXPECT_FALSE(notice.over(500 + TIME)) << "no second frame for what the first one does";
  EXPECT_FALSE(notice.draws(true, 600 + TIME));
  EXPECT_FALSE(notice.over(700 + TIME));
}

TEST_F(Saves, AFrameThatStillShowsItIsFollowedByOneWithout) {
  Notice notice;
  report(false);
  notice.look();
  notice.draws(true, 0);
  notice.shown(500);
  notice.frame();
  EXPECT_TRUE(notice.draws(true, 400 + TIME));
  notice.shown(900 + TIME);
  EXPECT_TRUE(notice.over(900 + TIME));
}

TEST_F(Saves, TheClockMayWrap) {
  Notice notice;
  report(false);
  notice.look();
  notice.draws(true, 0);
  const unsigned long late = static_cast<unsigned long>(-1) - 100;
  notice.shown(late);
  EXPECT_FALSE(notice.over(late + 200));
  EXPECT_TRUE(notice.over(late + TIME));
}

TEST_F(Saves, TwoScreensSayItOnce) {
  Notice home;
  Notice page;
  report(false);
  EXPECT_TRUE(home.look());
  EXPECT_FALSE(page.look()) << "Home said it already";
}
