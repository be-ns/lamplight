"""T9: fifty times sleep and wake, half of them at Night. The same page, the same light and the same ink each time."""

from lampsim import NEXT_PAGE, Magazine, ReaderCase

FIRST_PAGE = "idle\nwait 500\ntap 240 150\nidle\nwait 1500\n" + NEXT_PAGE
TIMES = 25


class Sleep(ReaderCase):
    def sleeps(self, start):
        """Sleeps and wakes, turns a page every fifth time, and compares what is before and after."""
        Magazine(self.card, issues=2, pieces=2)
        script = start
        for i in range(TIMES):
            script += f"shot before{i}\nsleep\nwait {(1, 60000, 3600000)[i % 3]}\nshot asleep{i}\nwake\nidle\nwait 1500\nshot after{i}\n"
            script += NEXT_PAGE if i % 5 == 4 else ""
        run = self.run_script(script + "wait 3000\n")
        sleeps = [event for event in run.events if event["type"] == "sleep"]
        self.assertEqual(len(sleeps), TIMES)
        for i in range(TIMES):
            with self.subTest(sleep=i + 1):
                self.assertSamePage(run.shot(f"before{i}"), run.shot(f"after{i}"))
                self.assertEqual(run.light(f"before{i}"), run.light(f"after{i}"))
                self.assertEqual(run.light(f"asleep{i}")[2:], (0, 0))
                brightest = sum(run.light(f"before{i}")[2:])
                self.assertLessEqual(
                    max((e["cool"] + e["warm"] for e in run.between(f"asleep{i}", f"after{i}", "light")), default=0),
                    brightest,
                )
        return run

    def test_with_the_light_off(self):
        self.assertEqual(self.sleeps(FIRST_PAGE + "wait 3000\n").light()[2:], (0, 0))

    def test_at_night(self):
        run = self.sleeps(FIRST_PAGE + "home\nidle\nwait 3000\n")
        self.assertEqual(run.light(), (4882, 13, 0, 9))
        self.assertTrue(run.lamplight("light")["is_night"])

    def test_with_the_day_light(self):
        """Not asked for by the spec, but the third state that must come back."""
        self.settings(frontlightOn=1, frontlightBrightness=40, frontlightWarmth=50)
        self.assertGreater(sum(self.sleeps(FIRST_PAGE + "wait 3000\n").light()[2:]), 0)
