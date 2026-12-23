"""The first start, the choices in Settings, and what a start does with crashes and damaged files."""

import json
import re
import unittest

from lampsim import EVENING, NEXT_PAGE, OPEN_FIRST_BOOK, ReaderCase, book, png, prose

SETTINGS = "tap 430 28\nidle\n"
SYSTEM, DISPLAY, LIGHT, READER = (f"tap 200 {y}\nidle\n" for y in (150, 234, 318, 402))
CROSSPOINT_SETTINGS = "tap 200 563\nidle\n"  # on CrossPoint's home without an open book
SWITCH = "tap 200 262\nwait 3000\nidle\nwait 500\n"  # the row "Lamplight" in System
YES, NO = "tap 130 672\nidle\nwait 500\n", "tap 340 672\nidle\nwait 500\n"
QUESTION = "Are the edges of these letters clean?"
NIGHT = "home\nidle\nwait 1500\n"
OPEN_SHEET = "drag 240 4 240 300 200\nidle\nwait 500\n"
CLOSE_SHEET = "tap 240 600\nidle\nwait 500\n"
ASKED = "idle\nwait 500\nhome\nwait 1500\nidle\n"  # in the evening Night asks for the lowest light
START, KEEP = "tap 134 672\nidle\n", "tap 340 672\nidle\n"
TAP_THE_PAGE = "tap 240 300\nidle\n"
GRAYS = set(range(1, 255))


class Start(ReaderCase):
    def setUp(self):
        super().setUp()
        book(self.card / "Books" / "A.epub", "A", [prose(40)])

    def saved(self, run):
        return run.json(".crosspoint/settings.json")

    def answered(self, **values):
        """light.json of a reader who chose a lowest light, so that Night asks nothing."""
        path = self.card / ".crosspoint" / "lamplight" / "light.json"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps({"version": 1, "floor_asked": True, **values}))


class GrayLetters(Start):
    def setUp(self):
        super().setUp()
        self.settings(grayAsked=0)

    def test_the_first_start_asks_once(self):
        for answer, kept in ((YES, 1), (NO, 0)):
            with self.subTest(kept=kept):
                run = self.run_script("idle\nwait 500\nshot asked\ntext asked\n" + answer + "shot home\ntext home\n")
                self.assertIn(QUESTION, run.said("asked"))
                line = run.shot("asked")[300:350]
                self.assertTrue(set(b"".join(line)) & GRAYS, "the line of letters has gray edges")
                rest = run.shot("asked")[380:]
                self.assertFalse(set(b"".join(rest)) & GRAYS, "nothing else has")
                self.assertIn("Settings", run.said("home"))
                self.assertEqual((self.saved(run)["textAntiAliasing"], self.saved(run)["grayAsked"]), (kept, 1))
                run = self.run_script(
                    "crash\nidle\nkey power\nidle\nwait 500\ntext home2\nshot home2\n", "--continue"
                )
                self.assertNotIn(QUESTION, run.said("home2"))

    def test_the_answer_reaches_the_page(self):
        for answer, gray in ((YES, True), (NO, False)):
            with self.subTest(gray=gray):
                run = self.run_script("idle\nwait 500\n" + answer + OPEN_FIRST_BOOK + NEXT_PAGE + "shot page\n")
                self.assertEqual(bool(run.shot("page").tones() & GRAYS), gray)

    def test_a_restart_in_the_middle_does_not_ask_again(self):
        run = self.run_script("idle\nwait 500\ntext asked\nsleep\nwake\nidle\nwait 500\nshot after\ntext after\n")
        self.assertIn(QUESTION, run.said("asked"))
        self.assertNotIn(QUESTION, run.said("after"))
        self.assertEqual(self.saved(run)["textAntiAliasing"], 1)

    def test_letters_without_gray_edges_need_no_question(self):
        self.settings(grayAsked=0, textAntiAliasing=0)
        run = self.run_script("idle\nwait 500\ntext home\nshot home\n")
        self.assertNotIn(QUESTION, run.said("home"))

    def test_not_after_a_crash_report_or_in_safe_mode(self):
        run = self.run_script("crash\nidle\ntext one\ncrash\nidle\ncrash\nidle\ntext three\nkey power\nidle\ntext home\n")
        for name in ("one", "three", "home"):
            self.assertNotIn(QUESTION, run.said(name))


def words(run, name):
    """The words of the page, without the folio, in reading order."""
    return [w["text"] for w in sorted(run.text(name), key=lambda w: (w["baseline"], w["x"])) if w["baseline"] < 740]


class WhiteOnBlack(Start):
    """A choice for the night: it sends back less light, so the letters are two sizes larger."""

    def setUp(self):
        super().setUp()
        self.answered()
        self.settings(whiteAtNight=1)

    def pitch(self, run, name):
        lines = sorted({w["baseline"] for w in run.text(name) if w["baseline"] < 740})
        return min(b - a for a, b in zip(lines, lines[1:]))

    def test_night_is_white_on_black_and_larger_and_day_is_as_before(self):
        run = self.run_script(
            OPEN_FIRST_BOOK + NEXT_PAGE * 2 + "shot day\ntext day\n" + NIGHT + "shot night\ntext night\n"
            + NIGHT + "shot again\ntext again\n"
        )
        self.assertLess(run.shot("day").black(), 480 * 800 // 4)
        self.assertGreater(run.shot("night").black(), 480 * 800 // 2)
        self.assertEqual(run.shot("night").tones(), {0, 255}, "no gray edges")
        self.assertTrue(run.shot("again").tones() & GRAYS)
        self.assertGreater(self.pitch(run, "night"), self.pitch(run, "day"))
        self.assertEqual(run.text("day"), run.text("again"))
        self.assertEqual(self.saved(run)["fontSize"], 15, "the chosen size stays")

    def test_the_first_line_stays_on_the_grid(self):
        run = self.run_script(OPEN_FIRST_BOOK + NEXT_PAGE + "text day\n" + NIGHT + "text night\n" + NEXT_PAGE + "text next\n")
        for name in ("day", "night", "next"):
            self.assertEqual(min(w["baseline"] for w in run.text(name)), 62, name)

    def test_the_place_is_kept(self):
        # Eight changes on one page, then a page turned at Night and the way back.
        run = self.run_script(
            OPEN_FIRST_BOOK + NEXT_PAGE * 3 + "text day\n" + NIGHT + "text night\n" + NIGHT * 7 + "text again\n"
            + NIGHT + NEXT_PAGE + "text turned\n" + NIGHT + "text back\n"
        )
        day, night, turned, back = (words(run, name) for name in ("day", "night", "turned", "back"))
        self.assertEqual(day, words(run, "again"))
        self.assertIn(" ".join(day[:4]), " ".join(night), "the top of the day page is on the night page")
        self.assertIn(" ".join(turned[:4]), " ".join(back))

    def test_the_place_is_kept_after_sleep_and_a_restart(self):
        run = self.run_script(
            OPEN_FIRST_BOOK + NEXT_PAGE * 3 + NIGHT + "shot night\ntext night\nsleep\nwake\nidle\nwait 1500\n"
            "shot woke\ntext woke\n" + NIGHT + "text day\n"
        )
        self.assertEqual(words(run, "night"), words(run, "woke"))
        self.assertSameShot(run.shot("night")[:740], run.shot("woke")[:740])  # the time left is known better now
        self.assertTrue(set(words(run, "night")) & set(words(run, "day")))

    def test_pictures_keep_all_their_tones(self):
        # Bars from black to white. In print and on the glass each must be darker or lighter than the one before.
        book(self.card / "Books" / "A.epub", "A",
             ["<p>One.</p><div><img src='bars.png'/></div>" + prose(4)],
             {"bars.png": png(400, 240, lambda x, y: x // 50 * 36)})
        for at_night, script in ((1, NIGHT), (0, "")):
            with self.subTest(at_night=at_night):
                self.settings(whiteAtNight=at_night, screenInverted=1 - at_night)
                run = self.run_script(OPEN_FIRST_BOOK + script + "shot page\n")
                rows = [y for y, row in enumerate(run.shot("page")) if 40 < row[60:420].count(0) < 330]
                middle = run.shot("page")[rows[len(rows) // 2] - 20 : rows[len(rows) // 2] + 20]
                light = [sum(sum(row[45 + 50 * bar : 75 + 50 * bar]) for row in middle) / 1200 for bar in range(8)]
                self.assertEqual(light, sorted(light))
                self.assertGreaterEqual(len({round(v / 12) for v in light}), 6, light)

    def test_the_button_on_the_sheet_and_the_row_in_settings(self):
        self.settings()
        run = self.run_script(
            OPEN_FIRST_BOOK + NIGHT + OPEN_SHEET + "tap 130 334\nidle\nshot sheet\n" + CLOSE_SHEET + "shot on\n"
            + NIGHT + "shot day\n" + "home_hold\nwait 500\nidle\n" + SETTINGS + LIGHT
            + "tap 200 200\nidle\nwait 500\ntext light\n" + "home\nidle\n" + "tap 240 150\nidle\nwait 1500\n" + NIGHT + "shot off\n"
        )
        self.assertGreater(run.shot("on").black(), 480 * 800 // 2)
        self.assertLess(run.shot("day").black(), 480 * 800 // 4)
        self.assertLess(run.shot("off").black(), 480 * 800 // 4)
        self.assertIn("White on black at night", run.said("light"))
        self.assertEqual((self.saved(run)["whiteAtNight"], self.saved(run)["screenInverted"]), (0, 0))


class CleanPage(Start):
    """Clearing old traces from the panel: once on request, or with each change to or from Night."""

    def setUp(self):
        super().setUp()
        self.answered()

    def modes(self, run, first, last):
        """The refreshes between two shots, without the gray edges that follow a page of the day."""
        return [e["mode"] for e in run.between(first, last) if e["mode"] not in ("gray_overlay", "text_first")]

    def test_the_button_clears_the_page_below(self):
        for name, start in (("home", "idle\nwait 500\n"), ("book", OPEN_FIRST_BOOK + NEXT_PAGE)):
            for night in ("", NIGHT):
                with self.subTest(screen=name, night=bool(night)):
                    run = self.run_script(
                        start + night + "shot before\n" + OPEN_SHEET + "shot sheet\ntap 340 334\nidle\nwait 500\nshot after\n"
                    )
                    self.assertEqual(self.modes(run, "sheet", "after"), ["full"])
                    self.assertSameShot(run.shot("before"), run.shot("after"))

    def night_changes(self, script, **settings):
        self.settings(**settings)
        return self.run_script(script)

    def test_after_each_change_when_it_is_chosen(self):
        for name, start in (("home", "idle\nwait 500\n"), ("book", OPEN_FIRST_BOOK + NEXT_PAGE)):
            for clean in (0, 1):
                with self.subTest(screen=name, clean=clean):
                    run = self.night_changes(
                        start + "shot day\n" + NIGHT + "shot night\n" + NIGHT + "shot again\n", cleanAfterNight=clean
                    )
                    for first, last in (("day", "night"), ("night", "again")):
                        modes = self.modes(run, first, last)
                        self.assertEqual(len(modes), 1, modes)
                        self.assertEqual(modes[0] == "half", bool(clean), modes)

    def test_a_page_with_a_picture_is_cleaned_too(self):
        book(self.card / "Books" / "A.epub", "A",
             ["<p>One.</p><div><img src='ramp.png'/></div>" + prose(4)], {"ramp.png": png(400, 240, lambda x, y: x * 255 // 399)})
        run = self.night_changes(OPEN_FIRST_BOOK + "shot day\n" + NIGHT + "shot night\n" + OPEN_SHEET
                                 + "shot sheet\ntap 340 334\nidle\nwait 500\nshot after\n", cleanAfterNight=1)
        self.assertEqual(self.modes(run, "day", "night"), ["half"])
        self.assertEqual(self.modes(run, "sheet", "after"), ["full"])
        self.assertSameShot(run.shot("night"), run.shot("after"))

    def test_from_the_sheet_the_page_below_is_cleaned(self):
        for clean in (0, 1):
            with self.subTest(clean=clean):
                run = self.night_changes(
                    OPEN_FIRST_BOOK + NEXT_PAGE + OPEN_SHEET + "shot sheet\ntap 240 76\nidle\nwait 1500\nshot night\n"
                    + CLOSE_SHEET + "shot page\n", cleanAfterNight=clean,
                )
                self.assertNotIn("half", self.modes(run, "sheet", "night"))
                self.assertEqual("half" in self.modes(run, "night", "page"), bool(clean))

    def test_the_row_in_settings(self):
        run = self.run_script("idle\nwait 500\n" + SETTINGS + READER + "tap 200 276\nidle\nhome\nidle\nshot home\n")
        self.assertEqual(self.saved(run)["cleanAfterNight"], 1)


class Notices(Start):
    def test_low_battery_is_said_on_home(self):
        run = self.run_script("battery 19\nidle\nwait 500\ntext low\n")
        self.assertIn("battery low", run.said("low"))
        run = self.run_script("battery 20\nidle\nwait 500\ntext enough\n")
        self.assertNotIn("battery low", run.said("enough"))

    def test_networks_are_not_counted_before_the_scan(self):
        run = self.run_script(
            "idle\nwait 500\n" + SETTINGS + "tap 200 654\nidle\ntap 200 387\nwait 1200\ntext scan\nwait 3000\nidle\ntext done\n"
        )
        self.assertIn("Scanning", run.said("scan"))
        self.assertNotIn("networks found", run.said("scan"))
        self.assertIn("0 networks found", run.said("done"))


class HomeKey(Start):
    def test_the_serial_command_is_the_key(self):
        self.answered()
        run = self.run_script(
            OPEN_FIRST_BOOK + NEXT_PAGE + "shot day\ncmd HOMEKEY 100\nwait 2500\nidle\nshot night\ncmd HOMEKEY\nwait 2500\nidle\n"
            "shot again\ncmd HOMEKEY 800\nwait 1500\nidle\ntext home\n"
        )
        self.assertEqual(run.light("night")[:2], (4882, 13))
        self.assertSameShot(run.shot("day"), run.shot("again"))
        self.assertIn("Settings", run.said("home"))


class SafeMode(Start):
    REPORT = "crash\nidle\n" * 3

    def test_three_crashes_and_the_way_back(self):
        run = self.run_script(
            "idle\nwait 500\n" + self.REPORT + "shot report\ntext report\ntap 240 700\nidle\nshot home\ntext home\n"
            + CROSSPOINT_SETTINGS + SYSTEM + "shot system\ntext system\n" + SWITCH + "shot back\ntext back\n"
        )
        self.assertIn("Lamplight is off, because it did not start three times. You can turn it on in Settings.",
                      run.said("report"))
        self.assertIn("Browse Files", run.said("home"))
        self.assertIn("Lamplight", run.said("system"))
        self.assertIn("READ IT NOW", run.said("back"))
        self.assertEqual(self.saved(run)["lamplight"], 1)

    def test_a_minute_of_use_forgets_the_crashes(self):
        run = self.run_script("idle\ncrash\nidle\ncrash\nidle\ntap 240 700\nidle\nwait 65000\ncrash\nidle\ntext third\n")
        self.assertNotIn("Lamplight is off", run.said("third"))


class Switch(Start):
    def test_off_and_on_again(self):
        run = self.run_script(
            "idle\nwait 500\n" + SETTINGS + SYSTEM + SWITCH + "shot off\ntext off\n"
            + CROSSPOINT_SETTINGS + SYSTEM + SWITCH + "shot on\ntext on\n"
        )
        self.assertIn("Browse Files", run.said("off"))
        self.assertIn("READ IT NOW", run.said("on"))
        self.assertEqual([e["reason"] for e in run.events if e["type"] == "boot"], ["power_on", "software", "software"])


class LowestLight(Start):
    """The question of the first evening: how much light is enough."""

    HINT = ("Sit where you read at night.", "one step at a time.")
    TO_READ = ("When you can read", "that you can see it.")

    def step(self, run, shot):
        return int(re.search(r"tep (\d) of 8", run.said(shot))[1])

    def test_the_first_step_waits_for_start(self):
        run = self.run_script(
            ASKED + "shot asked\ntext asked\nwait 60000\ntap 240 300\nwait 60000\nshot waits\ntext waits\n"
            + START + "wait 5000\nidle\nshot rising\ntext rising\n" + TAP_THE_PAGE + "shot stopped\ntext stopped\n"
            "wait 60000\nshot stays\ntext stays\n" + START + "wait 60000\nshot end\ntext end\n",
            clock=EVENING,
        )
        for shot in ("asked", "waits"):
            self.assertEqual(self.step(run, shot), 1, shot)
            self.assertEqual(run.light(shot), (4882, 13, 0, 1), "two minutes for the eyes, in the light of step 1")
            self.assertNotIn("Start again", run.said(shot))
        self.assertIn(self.step(run, "rising"), (3, 4))
        self.assertNotIn("Stopped", run.said("rising"))
        self.assertIn("Start again", run.said("rising"))
        self.assertIn(f"Stopped at step {self.step(run, 'rising')} of 8", run.said("stopped"))
        self.assertEqual(run.said("stays"), run.said("stopped"))
        self.assertIn("Stopped at step 8 of 8", run.said("end"))

    def test_the_paragraphs_are_set_in_the_letters_that_are_read(self):
        """In large type only one of them has room: the hint until Start, then the one to read."""
        for size, both in ((12, True), (15, True), (17, True), (20, False), (22, False)):
            with self.subTest(size=size):
                self.settings(fontSize=size)
                run = self.run_script(
                    ASKED + "shot asked\ntext asked\n" + START + "shot rising\ntext rising\n", clock=EVENING
                )
                for shot, there, more in (("asked", self.HINT, self.TO_READ), ("rising", self.TO_READ, self.HINT)):
                    said = run.said(shot)
                    for words in there + (more if both else ()):
                        self.assertIn(words, said)
                    if not both:
                        self.assertNotIn(more[0], said)
                    lines = sorted({w["baseline"] for w in run.text(shot) if 120 < w["baseline"] < 508})
                    self.assertAlmostEqual(min(b - a for a, b in zip(lines, lines[1:])), size * 34 / 15, delta=1)
                    self.assertLess(lines[-1], 490, "clear of the meter")
                    # The foot of a large W stands 1 px out, and a full stop may hang on the right.
                    beside = [x for x in (*range(26), *range(460, 480)) if any(r[x] < 128 for r in run.shot(shot)[120:500])]
                    self.assertEqual(beside, [])

    def test_over_a_page_on_its_side(self):
        self.settings(orientation=1)
        run = self.run_script(
            OPEN_FIRST_BOOK + "key down\nidle\nwait 500\nshot page\n" + NIGHT + "shot asked\ntext asked\n"
            # The Home key goes back to the page, which is at Night then and has the same words.
            + "home\nidle\nwait 1500\nshot night\ntext night\n" + NIGHT + "shot day\n",
            clock=EVENING,
        )
        self.assertIn("Your lowest light", run.said("asked"))
        # Upright: the rule under the title and the two buttons are where they are on an upright screen.
        glass = run.shot("asked")
        self.assertTrue(all(v < 128 for v in glass[112][193:287]))
        self.assertGreater(sum(row[250:440].count(0) for row in glass[645:700]), 190 * 55 // 2, "Keep this is black")
        self.assertNotIn("Your lowest light", run.said("night"))
        self.assertNotIn("NEXT", run.said("night"), "the page, not Home")
        self.assertSameShot(run.shot("page"), run.shot("day"))

    def test_the_home_key_goes_back_and_held_goes_home(self):
        script = OPEN_FIRST_BOOK + NEXT_PAGE + "text page\n" + NIGHT + "text asked\n{}\nidle\nwait 1500\nshot after\ntext after\n"
        back = self.run_script(script.format("home"), clock=EVENING)
        self.assertIn("Your lowest light", back.said("asked"))
        self.assertEqual(words(back, "after"), words(back, "page"))
        self.assertEqual(back.light("after"), (4882, 13, 0, 9), "Night, at the light of the first start")
        self.assertIn("NEXT", self.run_script(script.format("home_hold"), clock=EVENING).said("after"))

    def test_the_light_sheet_does_not_open_over_it(self):
        run = self.run_script(ASKED + OPEN_SHEET + "text after\n", clock=EVENING)
        self.assertIn("Your lowest light", run.said("after"))
        self.assertNotIn("Clean the page", run.said("after"))


class LightFile(Start):
    def test_the_lowest_light_is_kept_over_a_restart(self):
        # Night in the evening asks for the lowest light. From Start on it rises every two seconds.
        run = self.run_script(
            ASKED + START + "wait 2500\nshot rising\ntext rising\n" + TAP_THE_PAGE + "shot found\n"
            + KEEP + "wait 2500\nshot kept\nsleep\nwake\nidle\nwait 1000\nshot woke\n",
            clock=EVENING,
        )
        self.assertIn("Your lowest light", run.said("rising"))
        saved = run.lamplight("light")
        self.assertTrue(saved["is_night"] and saved["floor_asked"])
        self.assertLess(saved["night_floor_step"], 6)
        self.assertEqual(run.light("kept"), run.light("woke"))
        self.assertEqual(run.light("woke"), run.light("found"))

    def test_a_damaged_file_is_set_aside(self):
        path = self.card / ".crosspoint" / "lamplight" / "light.json"
        path.parent.mkdir(parents=True, exist_ok=True)
        for content in ("", "{", "[1,2]", '{"version":1,"day_step":9', "\0\0\0\0"):
            with self.subTest(content=content):
                path.write_text(content)
                run = self.run_script("idle\nwait 500\nshot home\ntext home\nhome\nwait 2500\nidle\nshot night\n")
                self.assertIn("READ IT NOW", run.said("home"))
                self.assertEqual(run.file(".crosspoint/lamplight/light.json.bad"), content.encode())
                self.assertTrue(run.lamplight("light")["is_night"])

    def test_wild_values_are_brought_back_into_range(self):
        self.answered(light_on=True, day_step=200, warmth=250, night_floor_step=0)
        run = self.run_script("idle\nwait 500\nshot day\nhome\nwait 1500\nidle\nshot night\n")
        self.assertEqual(run.light("day"), (25000, 10, 0, 1023))
        self.assertEqual(run.light("night"), (4882, 13, 0, 1))


if __name__ == "__main__":
    unittest.main()
