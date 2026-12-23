"""What the two LEDs are told: every step, warmth, Night and its fades, and the steady light."""

import json
import unittest

from lampsim import OPEN_FIRST_BOOK, ReaderCase, book, prose

# The tables of docs/lamplight/spec.md, "Light".
DIM = [1, 2, 3, 4, 6, 9, 13, 19]  # steps 1 to 8: warm only, 4882 Hz, 13 bits
BRIGHT = [3, 4, 6, 9, 14, 20, 30, 45, 66, 98, 145, 215, 318, 470, 695, 1023]  # 9 to 24: 25000 Hz, 10 bits
STEADY = [1, 2, 3, 4, 5, 6, 8, 10]  # steps 1 to 8 when the light is steady: 9765 Hz, 12 bits

LEFT, RIGHT = 28, 452  # the ends of the two tracks
LIGHT_Y, WARMTH_Y = 194, 272
POWER = "key power 80\nwait 120\nkey power 80\nidle\nwait 1500\n"  # twice: the light on or off
OPEN_SHEET = "idle\nwait 500\ndrag 240 4 240 300 200\nidle\nwait 500\n"


def drag(y, start, end, ms=300):
    return f"drag {start} {y} {end} {y} {ms}\nidle\nwait 500\n"


def step(event):
    """The step that a light event shows."""
    total = event["cool"] + event["warm"]
    if total == 0:
        return 0
    if event["bits"] == 13:
        return 1 + DIM.index(total)
    if event["bits"] == 12:
        return 1 + STEADY.index(total)
    return 9 + BRIGHT.index(total)


class Light(ReaderCase):
    def light_file(self, **values):
        path = self.card / ".crosspoint" / "lamplight" / "light.json"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps({"version": 1, "light_on": True, "floor_asked": True, **values}))

    def lights(self, run, first, last):
        """The light events between two shots, without the third of a millisecond of dark while the timer changes."""
        events = run.between(first, last, "light")
        dark = lambda one, two: one["cool"] + one["warm"] == 0 and two["t"] - one["t"] <= 1 and one["hz"] != two["hz"]
        return [e for e, after in zip(events, [*events[1:], None]) if not (after and dark(e, after))]

    def duties(self, run, names):
        return [run.light(name) for name in names]

    def test_every_step_has_the_duty_of_the_table(self):
        names = [f"s{i}" for i in range(25)]
        for warmth in (0, 60, 100):
            with self.subTest(warmth=warmth):
                self.light_file(day_step=1, warmth=warmth)
                run = self.run_script(
                    OPEN_SHEET + "key down\nidle\nshot s0\n" + "".join(f"key up\nidle\nshot {n}\n" for n in names[1:])
                )
                wanted = [(4882, 13, 0, 0)] + [(4882, 13, 0, duty) for duty in DIM]
                for total in BRIGHT:
                    warm = (total * warmth + 50) // 100
                    wanted.append((25000, 10, total - warm, warm))
                self.assertEqual(self.duties(run, names), wanted)

    def test_steady_light_pulses_faster_in_the_dim_steps(self):
        self.light_file(day_step=1, steady=True)
        names = [f"s{i}" for i in range(1, 10)]
        run = self.run_script(OPEN_SHEET + "shot s1\n" + "".join(f"key up\nidle\nshot {n}\n" for n in names[1:]))
        got = self.duties(run, names)
        self.assertEqual(got[:8], [(9765, 12, 0, duty) for duty in STEADY])
        self.assertEqual(got[8][:2], (25000, 10), "the brighter steps stay as they are")

    def test_the_finger_reaches_both_ends_of_both_tracks(self):
        self.light_file(day_step=14, warmth=50)
        run = self.run_script(
            OPEN_SHEET
            + drag(LIGHT_Y, 240, RIGHT + 20) + "shot bright\n"
            + drag(WARMTH_Y, 240, RIGHT + 20) + "shot warm\n"
            + drag(WARMTH_Y, 240, 4) + "shot cool\n"
            + drag(LIGHT_Y, 240, 4) + "shot off\nwait 1500\n"
        )
        self.assertEqual(sum(run.light("bright")[2:]), 1023)
        self.assertEqual(run.light("warm"), (25000, 10, 0, 1023))
        self.assertEqual(run.light("cool"), (25000, 10, 1023, 0))
        self.assertEqual(run.light("off")[2:], (0, 0))
        self.assertFalse(run.lamplight("light")["light_on"])

    def assertCalmFade(self, events, start, end, longest):
        steps = [start]
        for event in events:  # a step can come twice, in another warmth
            if step(event) != steps[-1]:
                steps.append(step(event))
        way = 1 if end > start else -1
        self.assertEqual(steps, list(range(start, end + way, way)))
        self.assertLessEqual(events[-1]["t"] - events[0]["t"], longest)

    def test_night_and_back_step_by_step(self):
        for day, floor in ((14, 6), (24, 1), (3, 5), (6, 6)):
            with self.subTest(day=day, floor=floor):
                self.light_file(day_step=day, warmth=60, night_floor_step=floor)
                run = self.run_script(
                    "idle\nwait 500\nshot day\nhome\nwait 1500\nidle\nshot night\nhome\nwait 1500\nidle\nshot again\n"
                )
                self.assertEqual(run.light("night"), (4882, 13, 0, DIM[floor - 1]))
                self.assertEqual(run.light("again"), run.light("day"))
                if day != floor:
                    down, up = (day, floor), (floor, day)
                    longest = lambda fade: 620 if fade[1] > fade[0] else 280
                    self.assertCalmFade(self.lights(run, "day", "night"), *down, longest(down))
                    self.assertCalmFade(self.lights(run, "night", "again"), *up, longest(up))

    def test_night_from_a_light_that_was_off_goes_back_to_off(self):
        self.light_file(light_on=False, day_step=14)
        run = self.run_script("idle\nwait 500\nshot day\nhome\nwait 1500\nshot night\nhome\nwait 1500\nshot again\n")
        self.assertEqual(run.light("day")[2:], (0, 0))
        self.assertEqual(run.light("night"), (4882, 13, 0, DIM[5]))
        self.assertEqual(run.light("again")[2:], (0, 0))
        self.assertEqual({e["cool"] for e in self.lights(run, "day", "again")}, {0}, "warm all the way")

    def test_two_quick_taps_return_to_the_start(self):
        for gap in (20, 90, 180, 400):
            with self.subTest(gap=gap):
                self.light_file(day_step=17, warmth=30)
                run = self.run_script(
                    f"idle\nwait 500\nshot day\nhome\nwait {gap}\nhome\nwait 2500\nshot again\n"
                )
                self.assertEqual(run.light("again"), run.light("day"))
                steps = [step(e) for e in self.lights(run, "day", "again")]
                self.assertLessEqual(max(abs(a - b) for a, b in zip([17, *steps], steps)), 1, steps)
                self.assertEqual({k: run.lamplight("light")[k] for k in ("day_step", "warmth", "is_night")},
                                 {"day_step": 17, "warmth": 30, "is_night": False})

    def test_the_sheet_over_a_page_on_its_side(self):
        # The sheet is as wide as the page is in portrait and stands in the middle. Fingers and keys work the same.
        self.settings(orientation=1)
        self.light_file(day_step=14)
        book(self.card / "Books" / "A.epub", "A", [prose(40)])
        run = self.run_script(
            OPEN_FIRST_BOOK + "drag 2 400 300 400 150\nidle\nshot sheet\ntap 194 400\nidle\nshot middle\n"
            "drag 194 400 194 184 300\nidle\nshot end\nkey down\nidle\nshot less\n"
        )
        self.assertEqual([step(dict(zip(("hz", "bits", "cool", "warm"), run.light(n)))) for n in ("middle", "end")], [12, 24])
        self.assertEqual(sum(run.light("less")[2:]), BRIGHT[-2])

    def test_a_change_by_hand_at_night_is_the_new_day_light(self):
        self.light_file(day_step=14, is_night=True, return_state="day")
        run = self.run_script(OPEN_SHEET + "shot night\nkey up\nidle\nshot day\nwait 1500\n")
        self.assertEqual(run.light("night"), (4882, 13, 0, DIM[5]))
        self.assertEqual(run.light("day"), (4882, 13, 0, DIM[6]))
        saved = run.lamplight("light")
        self.assertEqual((saved["is_night"], saved["day_step"]), (False, 7))

    def test_night_that_ends_by_hand_keeps_its_color_but_not_as_the_chosen_one(self):
        # The light would jump from warm to cool under the finger.
        self.settings(frontlightWarmth=30, frontlightOn=1)
        self.light_file(day_step=14, warmth=30, is_night=True, return_state="day")
        run = self.run_script(
            OPEN_SHEET + drag(LIGHT_Y, 200, 300) + "shot day\ntap 240 600\nidle\nwait 3000\n" + POWER * 2 + "shot again\n"
        )
        self.assertEqual(run.light("day")[2], 0, "warm only, as at Night")
        saved = run.lamplight("light")
        self.assertEqual((saved["is_night"], saved["warmth"]), (False, 30))
        self.assertEqual(run.json(".crosspoint/settings.json")["frontlightWarmth"], 30)
        self.assertGreater(run.light("again")[2], 0, "off and on again, and the light has the chosen color")

    def test_the_warmth_that_was_moved_is_the_chosen_one(self):
        self.settings(frontlightWarmth=30, frontlightOn=1)
        self.light_file(day_step=14, warmth=30, is_night=True, return_state="day")
        run = self.run_script(OPEN_SHEET + drag(WARMTH_Y, 440, 240) + "tap 240 600\nidle\nwait 3000\n")
        self.assertEqual(run.lamplight("light")["warmth"], 50)
        self.assertEqual(run.json(".crosspoint/settings.json")["frontlightWarmth"], 50)

    def test_the_power_key_after_a_night_that_ended_in_the_dark(self):
        self.settings(frontlightWarmth=30, frontlightOn=0, frontlightBrightness=50)
        self.light_file(light_on=False, day_step=14, warmth=30)
        night = "home\nidle\nwait 1500\n"
        run = self.run_script(
            "idle\nwait 500\n" + POWER + "shot day\n" + POWER + night * 2 + "shot dark\n" + POWER + "shot again\n"
        )
        self.assertGreater(run.light("day")[2], 0)
        self.assertEqual(run.light("dark")[2:], (0, 0))
        self.assertEqual(run.light("again"), run.light("day"))

    def test_a_swipe_that_starts_on_a_track_closes_the_sheet(self):
        self.light_file(day_step=14, warmth=30)
        for y in (LIGHT_Y, WARMTH_Y):
            with self.subTest(y=y):
                run = self.run_script(
                    OPEN_SHEET + "shot before\ntext before\n"
                    f"drag 380 {y} 380 40 200\nidle\nwait 500\nshot after\ntext after\n"
                )
                self.assertIn("Clean the page", run.said("before"))
                self.assertNotIn("Clean the page", run.said("after"))
                self.assertEqual(self.lights(run, "before", "after"), [], "the light doesn't move")


if __name__ == "__main__":
    unittest.main()
