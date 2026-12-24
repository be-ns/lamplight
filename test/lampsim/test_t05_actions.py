"""T5: each call to action of the objects and each event of the light: the right screen, file and light."""

from lampsim import CLOCK, NEXT_PAGE, Magazine, book, known, prose, waits_for
from measure import NUMERAL_LEAD, ScreenCase, font_id

HOME = "idle\nwait 500\n"
LOOK = "idle\nwait 500\nshot {0}\ntext {0}\n".format
ISSUES = HOME + "tap 100 740\nidle\nwait 500\n"
CONTENTS = ISSUES + "tap 240 130\nidle\nwait 500\n"
FIRST_PIECE = CONTENTS + "tap 240 180\nidle\nwait 2000\n"
FIRST_PAGE = FIRST_PIECE + NEXT_PAGE
GO_HOME = "home_hold\nidle\nwait 800\n"
SAVED = "wait 3000\n"
DAY = 86400


class ActionCase(ScreenCase):
    def setUp(self):
        super().setUp()
        self.magazine = Magazine(self.card)

    def choose(self, start, row, choice, top=122, height=120, clock=CLOCK, more=()):
        """The script that holds a row and taps one of the words in the menu."""
        hold = f"hold 240 {top + height * row + height // 2} 700\nidle\nwait 500\n"
        run = self.run_script(start + hold + "text menu\nshot menu\n", *more, clock=clock)
        words = [word for word in run.text("menu") if word["text"] == choice]
        self.assertTrue(words, f"{choice!r} isn't in the menu: {run.said('menu')[-200:]}")
        return hold + f"tap {words[-1]['x'] + 20} {words[-1]['baseline'] - 8}\nidle\nwait 800\n"

    def chosen(self, run):
        return run.lamplight("next")["chosen"]

    def titles_in_next(self, run, shot="home"):
        """The first line of each row of Next on Home."""
        rows = [
            [p for p in run.pieces(shot) if p["x"] == 116 and top < p["baseline"] < top + 84] for top in (440, 524, 608)
        ]
        return [row[0]["text"] for row in rows if row]

    def state(self, run, path):
        items = {item["path"]: item["state"] for item in run.lamplight("states")["items"]}
        return items.get(path)


class Piece(ActionCase):
    def test_continue(self):
        """The first cell of Home opens the exact page."""
        script = (
            FIRST_PAGE
            + NEXT_PAGE
            + LOOK("before")
            + GO_HOME
            + LOOK("home")
            + "tap 240 200\nidle\nwait 1500\n"
            + LOOK("after")
        )
        run = self.run_script(script)
        self.assertIn("CONTINUE", run.said("home"))
        self.assertIn("The price", run.said("home"))
        self.assertRegex(run.said("home"), r"\d+ minutes? left|\d+ min")
        self.assertSamePage(run.shot("before"), run.shot("after"))

    def test_open_new_and_reading(self):
        """New: the opener. Reading: the exact page."""
        back = GO_HOME + CONTENTS + "text list\ntap 240 180\nidle\nwait 1500\n"
        run = self.run_script(FIRST_PIECE + LOOK("opener") + NEXT_PAGE * 2 + LOOK("before") + back + LOOK("after"))
        self.assertIn("Ada Quill", run.said("opener"))
        self.assertIn("reading", run.said("list"))
        self.assertSamePage(run.shot("before"), run.shot("after"))
        progress = list((run.out / "card-changes/.crosspoint").glob("epub_*/progress.bin"))
        self.assertEqual(len(progress), 1)
        # Opened from Home and from Next, too.
        run = self.run_script(HOME + "tap 240 480\nidle\nwait 1500\n" + LOOK("next"))
        self.assertIn("Why towns forgot how to build stairs", run.said("next"))

    def test_queue(self):
        start = FIRST_PAGE + GO_HOME + CONTENTS  # something is open, so that Next has its own rows
        run = self.run_script(start + self.choose(start, 2, "Read next") + SAVED + GO_HOME + LOOK("home"))
        self.assertEqual(self.chosen(run), [self.magazine.path("26", 3)])
        self.assertEqual(self.titles_in_next(run)[0], "Iron gates")

    def test_next_holds_five(self):
        script = CONTENTS
        for row in range(5):
            script += self.choose(script, row, "Read next")
        second = script + "drag 240 600 240 200 200\nidle\nwait 800\n"
        script = second + self.choose(second, 0, "Read next") + LOOK("full") + SAVED
        run = self.run_script(script)
        self.assertIn("Next holds five.", run.said("full"))
        self.assertIn("moved out.", run.said("full"))
        paths = [self.magazine.path("26", n) for n in range(1, 7)]
        self.assertEqual(self.chosen(run), [*paths[:4], paths[5]], "the last one leaves")
        self.assertIn("Why towns forgot", run.said("full"))

    def test_drop(self):
        path = self.magazine.path("26", 1)
        start = FIRST_PAGE + GO_HOME + CONTENTS
        run = self.run_script(start + self.choose(start, 0, "Drop") + LOOK("list") + SAVED + GO_HOME + LOOK("home"))
        self.assertEqual(self.state(run, path), "dropped")
        self.assertNotIn("The price", run.said("home"))
        self.assertNotIn("CONTINUE", run.said("home"))
        # Opening it again reverses it.
        again = start + self.choose(start, 0, "Drop") + GO_HOME + CONTENTS + "tap 240 180\nidle\nwait 1500\n"
        run = self.run_script(again + LOOK("page") + NEXT_PAGE + SAVED + GO_HOME + LOOK("home"))
        self.assertNotEqual(self.state(run, path), "dropped")
        self.assertIn("The price", run.said("home"))

    def test_past_the_last_page(self):
        """The piece is read, whatever the screen after it looks like, and leaves Continue."""
        book(self.card / "Books/A short one.epub", "A short one", [prose(1)])
        start = HOME + "tap 240 740\nidle\nwait 500\ntap 240 180\nidle\nwait 1500\n"
        run = self.run_script(start + LOOK("page") + NEXT_PAGE * 2 + LOOK("end") + SAVED + GO_HOME + LOOK("home"))
        self.assertEqual(self.state(run, "/Books/A short one.epub"), "finished")
        self.assertNotIn("A short one", run.said("home"))

    def test_a_missing_file(self):
        script = CONTENTS + self.choose(CONTENTS, 1, "Read next") + SAVED + "sleep\n"
        self.run_script(script)
        with self.card_image() as files:
            files.remove(self.magazine.path("26", 2))
        run = self.run_script("wake\n" + HOME + LOOK("home") + SAVED, "--continue")
        self.assertIn("This file is not on the card. It left the list.", run.said("home"))
        self.assertEqual(self.chosen(run), [])


class Passage(ActionCase):
    FIRST, LAST = (60, 315), (300, 350)  # words on the page

    def test_keep(self):
        keep = self.keep_words(FIRST_PAGE, self.FIRST)
        run = self.run_script(FIRST_PAGE + LOOK("before") + keep + LOOK("page") + SAVED)
        clippings = run.file("My Clippings.txt").decode()
        self.assertIn(f"\n{self.word_at(run, 'before', self.FIRST)['text']}\n", clippings)
        self.assertIn("The price of a bridge", clippings)
        # It is still there after a restart.
        again = self.run_script(HOME + "tap 240 200\nidle\nwait 1500\n" + LOOK("again"), "--continue")
        self.assertSamePage(run.shot("page"), again.shot("again"))

    @known("Q04")
    def test_hold_and_drag_in_one_movement(self):
        hold = "drag2 {} {} {} {} 800 600\nidle\nwait 500\n".format(*self.FIRST, *self.LAST)
        held = self.run_script(FIRST_PAGE + LOOK("before") + hold + LOOK("held"))
        words = held.text("before")
        first, last = (words.index(self.word_at(held, "before", place)) for place in (self.FIRST, self.LAST))
        self.assertGreater(last, first + 3)
        text = " ".join(word["text"] for word in words[first : last + 1])
        keep = hold + self.press(FIRST_PAGE + hold, "Keep" if "Keep" in held.said("held") else "Clip")
        self.assertIn(text, self.run_script(FIRST_PAGE + keep + SAVED).file("My Clippings.txt").decode())

    @waits_for("toolbar")
    def test_look_up(self):
        run = self.run_script(FIRST_PAGE + "hold 60 315 700\n" + LOOK("held"))
        self.assertIn("Keep", run.said("held"))
        self.assertIn("Look up", run.said("held"))


class Places(ActionCase):
    def test_issue_browse(self):
        for number, x, y in ((25, 70, 250), (13, 240, 450), (1, 410, 650)):
            with self.subTest(issue=number):
                run = self.run_script(ISSUES + f"tap {x} {y}\n" + LOOK("list"))
                self.assertIn(f"Issue {number} ", run.said("list") + " ")
                self.assertIn(self.magazine.pieces[f"{number:02d}"][0]["title"].split()[0], run.said("list"))

    def test_special_and_notes(self):
        run = self.run_script(
            ISSUES + "tap 100 730\n" + LOOK("special") + GO_HOME + ISSUES + "tap 240 730\n" + LOOK("notes")
        )
        self.assertIn("Special issue", run.said("special"))
        self.assertIn("Notes", run.said("notes"))

    def test_source_browse(self):
        book(self.card / "Books/The long road.epub", "The long road", [prose(9)] * 3)
        taps = {"issues": 90, "books": 240, "lessons": 390}
        run = self.run_script("".join(HOME + f"tap {x} 740\n" + LOOK(name) + GO_HOME for name, x in taps.items()))
        self.assertIn(font_id(*NUMERAL_LEAD[:2]), {p["font"] for p in run.pieces("issues")})
        self.assertIn("The long road", run.said("books"))
        self.assertIn("Nothing new. Send something from your computer.", run.said("lessons"))

    def test_topics(self):
        """A list of topics, and in a topic the newest first."""
        run = self.run_script(ISSUES + "tap 400 730\n" + LOOK("topics") + "tap 240 150\n" + LOOK("cities"))
        self.assertIn("Cities", run.said("topics"))
        pieces = [row for rows in self.magazine.pieces.values() for row in rows if row["topic"] == "Cities"]
        pieces.sort(key=lambda row: row["published"], reverse=True)
        titles = [p["text"] for p in run.pieces("cities") if p["x"] == 116]
        for row in pieces[:3]:
            self.assertTrue(any(row["title"].startswith(title) for title in titles), (row["title"], titles))
        self.assertTrue(pieces[0]["title"].startswith(titles[0]), (pieces[0]["title"], titles))

    def test_older_issues(self):
        """More than 26 issues: a swipe shows the older ones."""
        self.magazine = Magazine(self.card, issues=31, pieces=1)
        run = self.run_script(ISSUES + LOOK("first") + "drag 240 600 240 200 200\n" + LOOK("older"))
        self.assertIn("31", run.said("first"))
        for number in ("5", "4", "3", "2", "1"):
            self.assertIn(number, [p["text"] for p in run.pieces("older")])


class Next(ActionCase):
    HOME_ROW = {"top": 440, "height": 84}

    def test_move_to_top(self):
        start = FIRST_PAGE + GO_HOME + LOOK("before")
        run = self.run_script(start + self.choose(start, 2, "Move to top", **self.HOME_ROW) + LOOK("after") + SAVED)
        self.assertEqual(self.titles_in_next(run, "after")[0], self.titles_in_next(run, "before")[2])
        self.assertEqual(len(self.chosen(run)), 1)

    def test_not_now(self):
        """It leaves, its state stays, and it isn't offered again for seven days."""
        start = HOME + LOOK("before")
        script = start + self.choose(start, 1, "Not now", **self.HOME_ROW) + LOOK("after") + SAVED
        script += (
            f"sleep\nclock {5 * DAY}\nwake\n"
            + HOME
            + LOOK("day5")
            + f"sleep\nclock {4 * DAY}\nwake\n"
            + HOME
            + LOOK("day9")
        )
        run = self.run_script(script)
        gone = self.titles_in_next(run, "before")[1]
        self.assertNotIn(gone, self.titles_in_next(run, "after"))
        self.assertNotIn(gone, self.titles_in_next(run, "day5"))
        self.assertIn(gone, self.titles_in_next(run, "day9"))
        self.assertIsNone(
            self.state(run, self.magazine.path("26", 2)) if run.wrote(".crosspoint/lamplight/states.json") else None
        )

    def test_a_fresh_card_is_filled(self):
        """The next of the newest issue, one from the archive, and the newest book or lesson."""
        book(self.card / "Books/The long road.epub", "The long road", [prose(9)] * 3)
        run = self.run_script(FIRST_PAGE + GO_HOME + LOOK("home"))
        titles = self.titles_in_next(run)
        self.assertEqual(len(titles), 3)
        self.assertTrue(titles[0].startswith("How to dig a canal"), titles[0])
        self.assertIn("The long road", titles)


class Light(ActionCase):
    """The events of light.state_machine."""

    DAY_LIGHT = (25000, 10)
    FLOOR = (4882, 13, 0, 9)  # step 6, warm only

    def light(self, run):
        saved = run.lamplight("light")
        return saved["light_on"], saved["is_night"], saved["day_step"], saved["warmth"]

    def test_night_from_off_and_back(self):
        run = self.run_script(
            FIRST_PAGE + LOOK("off") + "home\n" + LOOK("night") + "wait 2000\nshot saved\nhome\n" + LOOK("back") + SAVED
        )
        self.assertEqual(run.light("off")[2:], (0, 0))
        self.assertEqual(run.light("night"), self.FLOOR)
        self.assertEqual(run.light()[2:], (0, 0))
        self.assertSamePage(run.shot("off"), run.shot("back"))
        self.assertGreater(run.shot("night").black(), run.shot("off").black())
        self.assertEqual(self.light(run)[:2], (False, False))

    def test_night_from_day_and_back(self):
        self.settings(frontlightOn=1, frontlightBrightness=50, frontlightWarmth=30)
        run = self.run_script(FIRST_PAGE + LOOK("day") + "home\n" + LOOK("night") + "home\n" + LOOK("back") + SAVED)
        self.assertEqual(run.light("day")[:2], self.DAY_LIGHT)
        self.assertEqual(run.light("night"), self.FLOOR)
        self.assertEqual(run.light("back"), run.light("day"))
        self.assertSamePage(run.shot("day"), run.shot("back"))

    def test_a_change_at_night_makes_it_day(self):
        sheet = "home\nidle\nwait 1500\ndrag 240 2 240 300 200\nidle\nwait 800\n"
        for y, name in ((194, "light"), (272, "warmth")):
            with self.subTest(track=name):
                run = self.run_script(FIRST_PAGE + sheet + f"tap 240 {y}\n" + LOOK("after") + SAVED)
                on, night, step, warmth = self.light(run)
                self.assertEqual((on, night), (True, False))
                if name == "light":
                    self.assertEqual(step, 12)
                else:
                    self.assertEqual((step, warmth), (6, 50))

    def test_sleep_and_wake(self):
        for clicks, name in (("", "off"), ("home\nidle\nwait 1500\n", "night")):
            with self.subTest(light=name):
                run = self.run_script(
                    FIRST_PAGE + clicks + LOOK("before") + "sleep\nshot asleep\nwake\n" + LOOK("after")
                )
                self.assertEqual(run.light("asleep")[2:], (0, 0))
                self.assertEqual(run.light(), run.light("before"))
                self.assertSamePage(run.shot("before"), run.shot("after"))
                boot = next(i for i, e in enumerate(run.events) if e["type"] == "boot" and e["boot"] == 2)
                levels = [e["cool"] + e["warm"] for e in run.events[boot:] if e["type"] == "light"]
                self.assertLessEqual(max(levels, default=0), sum(run.light("before")[2:]), "never brighter")
                # The right ink the first time: no second change of the page.
                pages = [e for e in run.events[boot:] if e["type"] == "refresh" and e["changed"] > 20000]
                self.assertLessEqual(len(pages), 1, pages)

    def test_home_key_elsewhere_goes_home(self):
        settings = HOME + "tap 440 20\nidle\nwait 800\n"
        for name, start in {"issues": ISSUES, "contents": CONTENTS, "settings": settings}.items():
            with self.subTest(screen=name):
                run = self.run_script(start + "home\n" + LOOK("after"))
                self.assertIn("NEXT", run.said("after"))
                self.assertEqual(run.light()[2:], (0, 0))

    def test_home_key_on_home(self):
        run = self.run_script(HOME + "home\n" + LOOK("night") + SAVED)
        self.assertIn("Magazine", run.said("night"))
        self.assertTrue(self.light(run)[1])

    def test_edges_of_the_page(self):
        """A slide on the left edge changes the light, on the right edge the warmth."""
        self.settings(frontlightOn=1, frontlightBrightness=50, frontlightWarmth=50)
        up = "drag {0} 600 {0} 300 600\nidle\nwait 3000\n".format
        run = self.run_script(
            FIRST_PAGE + SAVED + "shot a\n" + up(8) + "shot b\n" + up(472) + "shot c\n" + LOOK("page")
        )
        total = [sum(run.light(shot)[2:]) for shot in "abc"]
        self.assertGreater(total[1], total[0])
        self.assertEqual(total[2], total[1])
        self.assertNotEqual(run.light("b"), run.light("c"))

    def test_power_twice(self):
        click = "key power 80\nwait 120\nkey power 80\nidle\nwait 1500\n"
        run = self.run_script(FIRST_PAGE + SAVED + click + LOOK("on") + click + LOOK("off"))
        self.assertGreater(sum(run.light("on")[2:]), 0)
        self.assertEqual(run.light("off")[2:], (0, 0))

    def test_no_write_while_it_fades(self):
        """The power goes half a second after the key, and nothing was written yet. Three seconds later it was."""
        run = self.run_script(FIRST_PAGE + SAVED + "home\nwait 500\n")
        early = run.wrote(".crosspoint/lamplight/light.json") and run.lamplight("light")["is_night"]
        self.assertFalse(early, "written during the fade")
        self.assertTrue(self.run_script(FIRST_PAGE + SAVED + "home\n" + SAVED).lamplight("light")["is_night"])

    SHEET = "drag 240 2 240 300 200\nidle\nwait 800\n"

    def test_the_sheet_on_every_screen(self):
        """A swipe from the top edge opens it. A tap below it closes it, and a swipe up does."""
        topics = ISSUES + "tap 400 730\nidle\nwait 500\n"
        starts = {"home": HOME, "issues": ISSUES, "contents": CONTENTS, "topics": topics, "page": FIRST_PAGE}
        for name, start in starts.items():
            for close in ("tap 240 600\n", "drag 240 380 240 60 200\n"):
                with self.subTest(screen=name, close=close.split()[0]):
                    script = start + LOOK("before") + self.SHEET + LOOK("sheet") + close + LOOK("after")
                    run = self.run_script(script)
                    self.assertIn("Clean the page", run.said("sheet"))
                    self.assertSamePage(run.shot("before"), run.shot("after"))

    def test_clean_the_page(self):
        """With the only full refresh there is. The sheet is gone then, and the page is as before."""
        run = self.run_script(FIRST_PAGE + LOOK("before") + self.SHEET + "shot sheet\ntap 346 334\n" + LOOK("cleaned"))
        self.assertEqual([e["mode"] for e in run.between("before", "sheet") if e["mode"] == "full"], [])
        self.assertIn("full", [e["mode"] for e in run.between("sheet", "cleaned")])
        self.assertSamePage(run.shot("before"), run.shot("cleaned"))

    def test_white_on_black(self):
        """The button turns the page black, and again white."""
        press = self.SHEET + "tap 134 334\nidle\nwait 500\ntap 240 600\n"
        run = self.run_script(FIRST_PAGE + LOOK("day") + press + LOOK("black") + press + LOOK("again") + SAVED)
        self.assertGreater(run.shot("black").black(), 480 * 800 / 2)
        self.assertSamePage(run.shot("day"), run.shot("again"))

    @known("Q03")
    def test_warmth_while_the_light_is_off(self):
        sheet = FIRST_PAGE + "drag 240 2 240 300 200\nidle\nwait 800\n"
        run = self.run_script(sheet + "tap 450 272\n" + LOOK("after") + "tap 240 194\n" + LOOK("on") + SAVED)
        self.assertEqual(run.lamplight("light")["warmth"], 100)

    OFF = {"frontlightOn": 0, "frontlightBrightness": 50, "frontlightWarmth": 60}  # step 12 for later

    def assertNoLight(self, run, first, last):
        lit = [e for e in run.between(first, last, "light") if e["cool"] + e["warm"] > 0]
        self.assertEqual(lit, [], "the light came on")

    @staticmethod
    def value(run, shot, baseline):
        """What the sheet says at the right end of a label line: the newest of what was drawn there."""
        return [word["text"] for word in run.text(shot) if word["baseline"] == baseline and word["x"] > 300][-1]

    def test_the_light_stays_off_while_the_warmth_moves(self):
        """A tap and a slide on the Warmth track: the value and the knob follow, the light stays off."""
        self.settings(**self.OFF)
        slide = "drag 440 272 160 272 600\n"
        script = FIRST_PAGE + self.SHEET + "shot open\ntap 450 272\n" + LOOK("tapped") + slide + LOOK("slid")
        run = self.run_script(script + SAVED + "shot saved\n")
        self.assertNoLight(run, "open", "saved")
        self.assertEqual(run.light()[2:], (0, 0))
        for shot, value, knob in (("tapped", "10", 452), ("slid", "3", 155)):
            self.assertEqual(self.value(run, shot, 238), value)
            self.assertNode(run.shot(shot), knob, 272, 9)
            self.assertEqual(self.value(run, shot, 160), "off")
            self.assertNode(run.shot(shot), 28, 194, 9)
        self.assertEqual(self.light(run), (False, False, 12, 30))

    def test_warmth_chosen_while_off_is_there_after_sleep(self):
        """It is in light.json when the reader wakes, and the light comes on in that color."""
        self.settings(**self.OFF)
        choose = self.SHEET + "tap 450 272\nidle\nwait 300\ntap 240 600\nidle\nwait 500\n"
        script = FIRST_PAGE + "shot page\n" + choose + "sleep\nshot asleep\nwake\n" + LOOK("awake")
        run = self.run_script(script + self.SHEET + LOOK("sheet") + "tap 240 194\n" + LOOK("on") + SAVED)
        self.assertNoLight(run, "page", "sheet")
        self.assertEqual(self.value(run, "sheet", 238), "10")
        self.assertNode(run.shot("sheet"), 452, 272, 9)
        self.assertEqual(run.light(), (25000, 10, 0, 9), "step 12, all of it warm")
        self.assertEqual(self.light(run), (True, False, 12, 100))

        asleep = self.run_script(FIRST_PAGE + choose + "sleep\n")
        self.assertEqual(self.light(asleep), (False, False, 12, 100), "saved before it sleeps")

    def test_night_after_warmth_chosen_while_off(self):
        """Night has its own color, and goes back to a light that is off and keeps the chosen warmth."""
        self.settings(**self.OFF)
        choose = self.SHEET + "tap 28 272\nidle\nwait 300\ntap 240 600\nidle\nwait 500\n"
        night = "home\n" + LOOK("night") + "home\n" + LOOK("back")
        run = self.run_script(FIRST_PAGE + choose + night + SAVED)
        self.assertEqual(run.light("night"), self.FLOOR)
        self.assertEqual(run.light()[2:], (0, 0))
        self.assertEqual(self.light(run), (False, False, 12, 0))

    def test_edges_of_the_page_while_the_light_is_off(self):
        """Nothing on the page would show the change, so a slide on an edge changes nothing."""
        self.settings(**self.OFF)
        up = "drag {0} 600 {0} 300 600\nidle\nwait 1500\n".format
        run = self.run_script(FIRST_PAGE + "shot page\n" + up(472) + up(8) + SAVED + "shot after\n")
        self.assertNoLight(run, "page", "after")
        if run.wrote(".crosspoint/lamplight/light.json"):
            self.assertEqual(self.light(run), (False, False, 12, 60))
        saved = run.json(".crosspoint/settings.json")
        self.assertEqual({key: saved[key] for key in self.OFF}, self.OFF)


class Ways(ActionCase):
    """Home is never more than one action away, and a swipe to the right goes back."""

    BACK = "drag 100 400 380 400 150\nidle\nwait 800\n"

    def test_back(self):
        steps = {
            "issues": (ISSUES, "NEXT"),
            "contents": (CONTENTS, "THE NEWEST"),
            "topics": (ISSUES + "tap 400 730\nidle\nwait 500\n", "THE NEWEST"),
            "topic": (ISSUES + "tap 400 730\nidle\nwait 500\ntap 240 150\nidle\nwait 500\n", "Topics"),
            "settings": (HOME + "tap 440 20\nidle\nwait 800\n", "NEXT"),
        }
        for name, (start, sign) in steps.items():
            with self.subTest(screen=name):
                self.assertIn(sign, self.run_script(start + self.BACK + LOOK("after")).said("after"))

    def test_nothing_of_crosspoint_disappears(self):
        """Its screens are in Settings, under Card and connections."""
        settings = HOME + "tap 440 20\nidle\nwait 800\n"
        rows = self.press(settings, "Card and connections")
        said = self.run_script(settings + rows + LOOK("rows")).said("rows").lower()
        for name in ("files", "library", "file transfer", "usb drive", "plugins", "opds", "firmware"):
            self.assertIn(name, said)

    def test_swipes_in_the_reader(self):
        run = self.run_script(FIRST_PAGE + LOOK("one") + NEXT_PAGE + LOOK("two") + self.BACK + LOOK("back"))
        self.assertSamePage(run.shot("one"), run.shot("back"))

    def test_taps_and_keys_in_the_reader(self):
        """The left third goes back, the rest goes on, and the side keys do the same."""
        run = self.run_script(
            FIRST_PAGE
            + LOOK("one")
            + "tap 400 400\n"
            + LOOK("two")
            + "tap 60 400\n"
            + LOOK("back")
            + "key down\n"
            + LOOK("down")
            + "key up\n"
            + LOOK("up")
        )
        self.assertSamePage(run.shot("one"), run.shot("back"))
        self.assertSamePage(run.shot("two"), run.shot("down"))
        self.assertSamePage(run.shot("one"), run.shot("up"))

    def test_hold_the_home_key(self):
        for name, start in {"page": FIRST_PAGE, "contents": CONTENTS, "issues": ISSUES}.items():
            with self.subTest(screen=name):
                self.assertIn("NEXT", self.run_script(start + GO_HOME + LOOK("after")).said("after"))

    def test_wake_returns_to_the_page(self):
        run = self.run_script(FIRST_PAGE + NEXT_PAGE + LOOK("before") + "sleep\nwait 60000\nwake\n" + LOOK("after"))
        self.assertSamePage(run.shot("before"), run.shot("after"))


class Toolbar(ActionCase):
    """Contents, Text and More. In More: Passages, Drop, Show page as QR. No page numbers, percentages or sync."""

    OPEN = FIRST_PAGE + "tap 240 400\nidle\nwait 800\n"

    @waits_for("toolbar")
    def test_tiles(self):
        run = self.run_script(self.OPEN + LOOK("toolbar"))
        for word in ("Contents", "Text", "More"):
            self.assertIn(word, run.said("toolbar"))
        self.assertNotIn("%", run.said("toolbar"))
        for never in ("Sync", "Auto"):
            self.assertNotIn(never, run.said("toolbar"))

    @waits_for("toolbar")
    def test_more(self):
        run = self.run_script(self.OPEN + "text toolbar\n")
        more = next(word for word in run.text("toolbar") if word["text"] == "More")
        run = self.run_script(self.OPEN + f"tap {more['x'] + 10} {more['baseline'] - 10}\n" + LOOK("more"))
        for word in ("Passages", "Drop", "Show page as QR"):
            self.assertIn(word, run.said("more"))

    @waits_for("toolbar")
    def test_drop(self):
        more = self.OPEN + self.press(self.OPEN, "More")
        run = self.run_script(more + self.press(more, "Drop") + LOOK("after") + SAVED)
        self.assertEqual(self.state(run, self.magazine.path("26", 1)), "dropped")
        self.assertIn("NEXT", run.said("after"))
        self.assertNotIn("The price", run.said("after"))

    @waits_for("toolbar")
    def test_show_page_as_qr(self):
        more = self.OPEN + self.press(self.OPEN, "More")
        run = self.run_script(more + LOOK("more") + self.press(more, "Show page as QR") + LOOK("code"))
        self.assertEqual((qr_corners(run.shot("more")), qr_corners(run.shot("code"))), (0, 3))


def qr_corners(glass):
    """How many of the three large squares of a QR code are on the glass: black, white, three black, white, black."""
    found = []
    for y in range(0, 800, 2):
        runs = glass.runs(y)
        for (a, b), (c, d), (e, f) in zip(runs, runs[1:], runs[2:]):
            size = (f - a) / 7  # of one module
            if size < 2 or any(abs(part - size) > 1 for part in (b - a, c - b, (d - c) / 3, e - d, f - e)):
                continue
            x, down = (c + d) // 2, [run for run in glass.column_runs((c + d) // 2) if run[0] <= y < run[1]]
            if not down or abs(down[0][1] - down[0][0] - 3 * size) > 2:
                continue
            middle = sum(down[0]) // 2
            around = [(i, j) for i in (-1, 0, 1) for j in (-1, 0, 1) if i or j]
            rings = [
                all((glass[round(middle + j * at * size)][round(x + i * at * size)] < 128) == black for i, j in around)
                for at, black in ((2, False), (3, True))
                if 4 * size < middle < 800 - 4 * size
            ]
            if rings == [True, True] and all(abs(x - u) + abs(middle - v) > 7 * size for u, v in found):
                found.append((x, middle))
    return len(found)


class KeptPassage(ActionCase):
    """What can be done with a Passage, on Finish and in the list that the toolbar opens."""

    def setUp(self):
        super().setUp()
        book(self.card / "Books/A short one.epub", "A short one", [prose(1)])
        page = HOME + "tap 240 740\nidle\nwait 500\ntap 240 180\nidle\nwait 1500\n"
        self.page = page + LOOK("page") + self.keep_words(page, (60, 315), (300, 350)) + LOOK("marked")
        run = self.run_script(self.page + SAVED)
        self.words = run.file("My Clippings.txt").decode().split("\n\n")[1].split("\n")[0]

    def finish(self):
        """The Passage stands on Finish, its first line at 304."""
        return self.page + NEXT_PAGE, 300

    def toolbar(self):
        start = self.page + "tap 240 400\nidle\nwait 800\n"
        start += self.press(start, "More")
        start += self.press(start, "Passages")
        run = self.run_script(start + "idle\ntext list\n")
        return start, next(piece["baseline"] for piece in run.pieces("list") if self.words.startswith(piece["text"][:9]))

    def go_to(self, start, y):
        run = self.run_script(start + LOOK("list") + f"tap 240 {y - 6}\nidle\nwait 1000\n" + LOOK("after"))
        self.assertIn(self.words[:9], run.said("list"))
        self.assertSamePage(run.shot("marked"), run.shot("after"))

    def share(self, start, y):
        start += f"hold 240 {y - 6} 800\nidle\nwait 500\n"
        run = self.run_script(start + self.press(start, "Show as QR") + LOOK("code"))
        self.assertEqual(qr_corners(run.shot("code")), 3)

    def remove(self, start, y):
        """After one question. The page has no mark any more."""
        start += f"hold 240 {y - 6} 800\nidle\nwait 500\n"
        asked = start + self.press(start, "Remove")
        kept = self.run_script(asked + self.press(asked, "Keep it") + SAVED)
        self.assertIn(self.words.encode(), self.stores(kept))
        run = self.run_script(asked + self.press(asked, "Remove it for good") + LOOK("after") + SAVED)
        self.assertNotIn(self.words.encode(), self.stores(run))
        self.assertNotIn(self.words[:9], run.said("after"))

    @staticmethod
    def stores(run):
        """What the files with Passages hold. My Clippings.txt is a diary, and keeps everything."""
        files = (run.out / "card-changes/.crosspoint/clippings").glob("*.bin")
        return b"".join(file.read_bytes() for file in files)

    @waits_for("finish")
    def test_from_finish(self):
        for action in (self.go_to, self.share, self.remove):
            with self.subTest(action=action.__name__):
                action(*self.finish())

    @waits_for("toolbar")
    def test_from_the_toolbar(self):
        for action in (self.go_to, self.share, self.remove):
            with self.subTest(action=action.__name__):
                action(*self.toolbar())

    @waits_for("finish")
    def test_read_it_now(self):
        """The piece that Finish shows opens. It is the next one of the newest issue."""
        start, _ = self.finish()
        run = self.run_script(start + LOOK("finish") + self.press(start, "Read it now") + LOOK("opened"))
        self.assertIn("The price of a bridge", run.said("finish"))
        self.assertIn("The price of a bridge", run.said("opened"))
        self.assertNotIn("Finis", run.said("opened"))

    @waits_for("finish")
    def test_close(self):
        start, _ = self.finish()
        run = self.run_script(start + self.press(start, "Close") + LOOK("home"))
        self.assertIn("NEXT", run.said("home"))
        self.assertIn("Magazine", run.said("home"))
