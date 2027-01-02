"""Sort: which pieces are on Home, and which were read."""

import json
import unittest

from lampsim import ReaderCase, book, dated, prose

PAUSE = "idle\nwait 500\n"
LOOK = "text {0}\nshot {0}\n".format
TILE = PAUSE + "tap 240 740\n" + PAUSE
SORT = TILE + "tap 430 95\n" + PAUSE
BACK = "drag 120 400 400 400 150\n" + PAUSE
HOME = "home_hold\n" + PAUSE
NEXT_PAGE = "drag 400 400 120 400 150\n" + PAUSE
ALL, CHOSEN = "tap 90 90\n" + PAUSE, "tap 400 90\n" + PAUSE  # tabs
TITLES = ["Ash", "Birch", "Cedar", "Date", "Elder", "Fir", "Gorse", "Hazel", "Iris"]  # newest first


def y_of(row):
    return 148 + 84 * row + 42


def add(row):
    """Also opens the menu of a piece that is on Home."""
    return f"tap 60 {y_of(row)}\n{PAUSE}"


def item(row, number, of):
    """An item of the menu below a row, or above it at the foot of the screen."""
    top, height = 148 + 84 * row, 64 * of
    menu = top + 84 if top + 84 + height + 8 <= 800 else top - height
    return f"tap 240 {menu + 64 * number + 32}\n{PAUSE}"


def take_off(row):
    return add(row) + item(row, 0, 1)


def tick(row):
    return f"tap 420 {y_of(row)}\n{PAUSE}"


class Sort(ReaderCase):
    def setUp(self):
        super().setUp()
        for age, title in enumerate(TITLES):
            path = self.card / "Articles" / f"{title}.epub"
            book(path, title, [prose(6), prose(6)], author="Ada Quill")
            dated(path, age * 3)
        path = self.card / ".crosspoint" / "lamplight" / "sources.json"
        path.parent.mkdir(parents=True, exist_ok=True)
        source = {"id": "a", "title": "Articles", "short_title": "Articles", "kind": "article", "folder": "/Articles"}
        path.write_text(json.dumps({"version": 1, "sources": [source]}))

    def titles(self, run, shot):
        return [word["text"] for word in run.text(shot) if word["text"] in TITLES]

    def ticked(self, run, shot):
        """Rows whose box has a tick."""
        glass = run.shot(shot)
        return [
            row for row in range(7) if any(v < 128 for line in glass[y_of(row) - 9 : y_of(row) + 9] for v in line[411:429])
        ]

    def numbers(self, run, shot):
        """{row: its place in Next}"""
        found = {}
        for word in run.text(shot):
            if word["text"].isdigit() and word["x"] < 100 and word["baseline"] > 148:
                found[(word["baseline"] - 148) // 84] = int(word["text"])
        return found

    def test_all_are_here_newest_first(self):
        run = self.run_script(SORT + LOOK("one") + "drag 240 600 240 200 150\n" + PAUSE + LOOK("two"))
        self.assertEqual(self.titles(run, "one"), TITLES[:7])
        self.assertEqual(self.titles(run, "two"), TITLES[7:])
        self.assertEqual((self.ticked(run, "one"), self.numbers(run, "one")), ([], {}))

    def test_a_tick_is_read_and_a_second_one_takes_it_back(self):
        run = self.run_script(
            SORT + tick(0) + tick(2) + LOOK("ticked") + tick(2) + LOOK("back") + HOME + LOOK("home")
            + "sleep\nwake\n" + PAUSE + HOME + SORT + LOOK("later")
        )
        self.assertEqual(self.ticked(run, "ticked"), [0, 2])
        self.assertEqual(self.titles(run, "ticked"), TITLES[:7], "a row stays where it is")
        self.assertEqual(self.ticked(run, "back"), [0])
        self.assertNotIn("Ash", self.titles(run, "home"))
        self.assertIn("Cedar", self.titles(run, "home"))
        self.assertEqual(self.ticked(run, "later"), [0])

    def test_unread_first(self):
        unread = "tap 240 90\n" + PAUSE
        run = self.run_script(SORT + tick(0) + tick(1) + unread + LOOK("unread") + "tap 90 90\n" + PAUSE + LOOK("newest"))
        self.assertEqual(self.titles(run, "unread"), TITLES[2:9])
        self.assertEqual(self.ticked(run, "unread"), [])
        self.assertEqual(self.titles(run, "newest"), TITLES[:7])
        self.assertEqual(self.ticked(run, "newest"), [0, 1])

    def test_home_has_them_in_the_order_they_were_added(self):
        run = self.run_script(SORT + add(6) + add(4) + add(5) + add(2) + LOOK("sort") + HOME + LOOK("home"))
        self.assertEqual(self.numbers(run, "sort"), {6: 1, 4: 2, 5: 3, 2: 4})
        self.assertEqual(self.titles(run, "home"), ["Gorse", "Elder", "Fir", "Cedar"])

    def test_what_was_taken_off_is_not_on_home(self):
        run = self.run_script(SORT + add(0) + take_off(0) + LOOK("sort") + HOME + LOOK("home"))
        self.assertEqual(self.numbers(run, "sort"), {})
        self.assertNotIn("Ash", self.titles(run, "home"))

    def test_nothing_leaves_home_for_a_sixth(self):
        run = self.run_script(SORT + "".join(add(row) for row in range(6)) + LOOK("said") + "tap 240 60\n" + PAUSE + LOOK("after"))
        self.assertIn("Home has five already.", run.said("said"))
        self.assertEqual(self.numbers(run, "after"), {0: 1, 1: 2, 2: 3, 3: 4, 4: 5})

    def test_what_is_on_home_has_a_list_of_its_own(self):
        """Also when it is from another source: nothing else tells what to take off a full Home."""
        for title in ("Oak", "Pine"):
            book(self.card / "Books" / f"{title}.epub", title, [prose(6)])
        path = self.card / ".crosspoint" / "lamplight" / "sources.json"
        sources = json.loads(path.read_text())
        sources["sources"].append({"id": "b", "title": "Books", "short_title": "Books", "kind": "book", "folder": "/Books"})
        path.write_text(json.dumps(sources))
        names = ["Oak", "Pine", *TITLES]

        def titles(shot):
            return [word["text"] for word in run.text(shot) if word["text"] in names]

        sort = "tap 430 95\n" + PAUSE
        run = self.run_script(
            PAUSE + "tap 120 740\n" + PAUSE + sort + CHOSEN + LOOK("none") + ALL + add(4) + add(1) + HOME
            + "tap 360 740\n" + PAUSE + sort + add(0) + CHOSEN + LOOK("chosen")
            + tick(1) + LOOK("ticked") + tick(1) + LOOK("back")
            + add(2) + item(2, 0, 2) + LOOK("bumped") + take_off(0) + LOOK("off")
        )
        self.assertIn("Until you add something", run.said("none"))
        chosen = titles("chosen")
        self.assertEqual(len(chosen), 3)
        self.assertEqual(chosen[:2], ["Elder", "Birch"])
        self.assertIn(chosen[2], ("Oak", "Pine"))
        self.assertEqual(self.numbers(run, "chosen"), {0: 1, 1: 2, 2: 3})
        self.assertEqual(titles("ticked"), chosen, "a row stays, so that a wrong touch can be taken back")
        self.assertEqual(self.numbers(run, "ticked"), {0: 1, 2: 2})
        self.assertEqual(self.numbers(run, "back"), {0: 1, 1: 2, 2: 3}, "in its place again")
        self.assertEqual(titles("bumped"), [chosen[2], chosen[0], chosen[1]])
        self.assertEqual(titles("off"), [chosen[0], chosen[1]])

    def test_unread_does_not_bring_back_what_was_taken_off(self):
        run = self.run_script(SORT + add(0) + tick(0) + add(0) + take_off(0) + tick(0) + LOOK("sort") + HOME + LOOK("home"))
        self.assertEqual((self.ticked(run, "sort"), self.numbers(run, "sort")), ([], {}))
        self.assertNotIn("Ash", self.titles(run, "home"))

    def test_unread_tells_when_home_is_full_again(self):
        run = self.run_script(SORT + "".join(add(row) for row in range(5)) + tick(0) + add(5) + tick(0) + LOOK("said"))
        self.assertIn("Home has five already.", run.said("said"))

    def test_read_and_back_keeps_a_rest(self):
        run = self.run_script(SORT + add(0) + take_off(0) + tick(0) + tick(0) + HOME + LOOK("home"))
        self.assertNotIn("Ash", self.titles(run, "home"))

    def test_taking_a_read_piece_off_home_leaves_it_read(self):
        drop = f"hold 240 {122 + 60} 900\nidle\ntap 240 {122 + 120 + 96}\n" + PAUSE
        run = self.run_script(TILE + drop + "tap 430 95\n" + PAUSE + tick(0) + add(0) + take_off(0) + LOOK("sort"))
        self.assertEqual((self.ticked(run, "sort"), self.numbers(run, "sort")), ([0], {}))
        self.assertNotIn("dropped", run.said("sort"))

    def test_a_number_goes_to_the_top_or_off_home(self):
        run = self.run_script(
            SORT + add(0) + add(1) + add(2) + add(2) + LOOK("menu") + item(2, 0, 2) + LOOK("bumped")
            + add(2) + LOOK("first") + item(2, 0, 1) + LOOK("off") + HOME + LOOK("home")
        )
        self.assertIn("Move to top", run.said("menu"))
        self.assertIn("Take off Home", run.said("menu"))
        self.assertEqual(self.numbers(run, "bumped"), {2: 1, 0: 2, 1: 3})
        self.assertNotIn("Move to top", run.said("first"), "it is there already")
        self.assertEqual(self.numbers(run, "off"), {0: 1, 1: 2})
        self.assertNotIn("Cedar", self.titles(run, "home"))

    def test_taking_it_back_drops_a_dropped_piece_again(self):
        drop = f"hold 240 {122 + 60} 900\nidle\ntap 240 {122 + 120 + 96}\n" + PAUSE  # the first row of the list
        for touch, back in ((tick(0), tick(0)), (add(0), take_off(0))):
            run = self.run_script(TILE + drop + "tap 430 95\n" + PAUSE + LOOK("before") + touch + LOOK("once") + back + LOOK("twice"))
            self.assertIn("dropped", run.said("before"))
            self.assertNotIn("dropped", run.said("once"))
            self.assertIn("dropped", run.said("twice"))

    def test_read_takes_it_off_home(self):
        run = self.run_script(SORT + add(3) + tick(3) + LOOK("sort"))
        self.assertEqual((self.ticked(run, "sort"), self.numbers(run, "sort")), ([3], {}))

    def test_a_piece_half_read_can_be_ticked(self):
        """It was the last one opened, and stands on a page in the middle."""
        begin = PAUSE + "tap 240 150\n" + PAUSE + "wait 2000\n" + NEXT_PAGE + NEXT_PAGE + HOME
        run = self.run_script(
            begin + LOOK("begun") + SORT + tick(0) + LOOK("ticked") + HOME + LOOK("home") + "sleep\nwake\n" + PAUSE + HOME
            + LOOK("woke") + SORT + LOOK("later") + tick(0) + HOME + LOOK("again")
        )
        self.assertIn("CONTINUE", run.said("begun"))
        self.assertEqual(self.ticked(run, "ticked"), [0])
        for shot in ("home", "woke"):
            self.assertNotIn("CONTINUE", run.said(shot))
            self.assertNotIn("Ash", self.titles(run, shot))
        self.assertEqual(self.ticked(run, "later"), [0])
        self.assertIn("CONTINUE", run.said("again"), "its place was not lost")

    def test_a_piece_read_to_its_end_can_be_unread(self):
        finish = PAUSE + "tap 240 150\n" + PAUSE + "wait 2000\n" + NEXT_PAGE * 12 + HOME
        run = self.run_script(finish + SORT + LOOK("finished") + tick(0) + LOOK("unread") + HOME + SORT + LOOK("later"))
        self.assertEqual(self.ticked(run, "finished"), [0])
        self.assertEqual(self.ticked(run, "unread"), [])
        self.assertEqual(self.ticked(run, "later"), [])

    def test_a_title_opens_the_piece_and_back_goes_to_the_list(self):
        run = self.run_script(SORT + tick(1) + BACK + LOOK("list") + "drag 240 600 240 200 150\n" + PAUSE + LOOK("end") + "tap 430 95\n" + PAUSE + f"tap 240 {y_of(0)}\n" + PAUSE + "wait 2000\n" + LOOK("page"))
        # What was read is at the end of the list.
        self.assertEqual(self.titles(run, "list"), ["Ash", "Cedar", "Date", "Elder", "Fir"])
        self.assertEqual(self.titles(run, "end"), ["Gorse", "Hazel", "Iris", "Birch"])
        self.assertIn("Ada Quill, read", run.said("end"))
        self.assertNotIn("READ", run.said("page").split())


if __name__ == "__main__":
    unittest.main()
