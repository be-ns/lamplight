"""T10: the log of the light. Every step is brighter than the one before it, two taps on the Home key bring back the
exact light, and no fade skips a step. The simulator logs what the firmware asks of the LEDs. What the light looks
like, and whether it flickers, only the device can show.
"""

from fractions import Fraction

from lampsim import NEXT_PAGE, Magazine, ReaderCase

FIRST_PAGE = "idle\nwait 500\ntap 240 150\nidle\nwait 1500\n" + NEXT_PAGE + "wait 2000\n"
SHEET = "drag 240 2 240 300 200\nidle\nwait 800\n"
NIGHT_DUTY = (1, 2, 3, 4, 6, 9, 13, 19)
DAY_DUTY = (3, 4, 6, 9, 14, 20, 30, 45, 66, 98, 145, 215, 318, 470, 695, 1023)
STEPS = [Fraction(duty, 8192) for duty in NIGHT_DUTY] + [Fraction(duty, 1024) for duty in DAY_DUTY]
LEFT, RIGHT = 28, 452  # the ends of the track for the light
CLOSE = "tap 240 600\nidle\nwait 2000\n"


def place(step):
    return round(LEFT + (RIGHT - LEFT) * step / 24)


def brightness(event):
    return Fraction(event["cool"] + event["warm"], 1 << event["bits"])


class LightLog(ReaderCase):
    def setUp(self):
        super().setUp()
        Magazine(self.card, issues=2, pieces=2)

    def fade(self, run, first, last):
        """[(ms, step)] of each change of the step between two shots."""
        changes = []
        events = run.between(first, last, "light")
        for i, event in enumerate(events):
            # The LEDs are dark for a third of a millisecond while their timer changes.
            if not brightness(event) and i + 1 < len(events) and events[i + 1]["t"] - event["t"] < 2:
                continue
            step = STEPS.index(brightness(event)) + 1 if brightness(event) else 0
            if not changes or changes[-1][1] != step:
                changes.append((event["t"], step))
        return changes

    def test_every_step(self):
        script = FIRST_PAGE + SHEET
        for step in range(1, 25):
            script += f"tap {place(step)} 194\nidle\nwait 1200\nshot s{step}\n"
        run = self.run_script(script)
        steps = [run.light(f"s{step}") for step in range(1, 25)]
        self.assertEqual([Fraction(cool + warm, 1 << bits) for hz, bits, cool, warm in steps], STEPS)
        self.assertEqual(sorted(set(STEPS)), STEPS)
        for step, (hz, bits, cool, warm) in enumerate(steps, 1):
            self.assertEqual((hz, bits), (4882, 13) if step <= 8 else (25000, 10))
            if step <= 8:
                self.assertEqual(cool, 0)

    def test_two_taps_bring_back_the_exact_light(self):
        script = FIRST_PAGE
        for step in range(1, 25):
            script += (
                SHEET + f"tap {place(step)} 194\nidle\nwait 800\ntap {60 + step * 14} 272\nidle\nwait 1200\n" + CLOSE
            )
            script += f"shot a{step}\nhome\nidle\nwait 1500\nshot n{step}\nhome\nidle\nwait 1500\nshot b{step}\n"
        run = self.run_script(script)
        for step in range(1, 25):
            with self.subTest(step=step):
                self.assertEqual(run.light(f"n{step}"), (4882, 13, 0, 9))
                self.assertEqual(run.light(f"a{step}"), run.light(f"b{step}"))
                hz, bits, cool, warm = run.light(f"a{step}")
                self.assertEqual(Fraction(cool + warm, 1 << bits), STEPS[step - 1])

    def test_no_fade_skips_a_step(self):
        """Down in 0.2 s, up in 0.6 s, one step after the other."""
        script = FIRST_PAGE
        starts = (24, 16, 10, 4)
        for step in starts:
            script += SHEET + f"tap {place(step)} 194\nidle\nwait 1200\n" + CLOSE
            script += f"shot a{step}\nhome\nidle\nwait 2500\nshot n{step}\nhome\nidle\nwait 2500\nshot b{step}\n"
        run = self.run_script(script)
        for step in starts:
            for name, start, end in ((f"a{step} n{step}", step, 6), (f"n{step} b{step}", 6, step)):
                with self.subTest(fade=f"{start} to {end}"):
                    changes = self.fade(run, *name.split())
                    way, ms = (1, 600) if end > start else (-1, 200)
                    self.assertEqual([k for _, k in changes if k != start], list(range(start + way, end + way, way)))
                    # The first step comes at once, and each one lasts the same time.
                    expected = ms - ms / abs(end - start)
                    self.assertAlmostEqual(changes[-1][0] - changes[0][0], expected, delta=40)

    def test_the_light_starts_within_a_tenth_of_a_second(self):
        run = self.run_script(FIRST_PAGE + "shot before\nhome\nidle\nwait 1500\nshot night\n")
        first = run.between("before", "night", "light")[0]
        self.assertLess(
            first["t"] - next(e for e in run.events if e.get("name") == "before")["t"],
            80 + 100,
            "the key is down for 80 ms",
        )
