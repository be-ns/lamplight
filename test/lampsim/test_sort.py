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
TITLES = ["Ash", "Birch", "Cedar", "Date", "Elder", "Fir", "Gorse", "Hazel", "Iris"]  # newest first


def y_of(row):
    return 148 + 84 * row + 42


def star(row):
    return f"tap 60 {y_of(row)}\n{PAUSE}"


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

    def starred(self, run, shot):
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
        self.assertEqual((self.ticked(run, "one"), self.starred(run, "one")), ([], {}))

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
        unread = "tap 350 90\n" + PAUSE
        run = self.run_script(SORT + tick(0) + tick(1) + unread + LOOK("unread") + "tap 120 90\n" + PAUSE + LOOK("newest"))
        self.assertEqual(self.titles(run, "unread"), TITLES[2:9])
        self.assertEqual(self.ticked(run, "unread"), [])
        self.assertEqual(self.titles(run, "newest"), TITLES[:7])
        self.assertEqual(self.ticked(run, "newest"), [0, 1])

    def test_stars_are_home_in_their_order(self):
        run = self.run_script(SORT + star(6) + star(4) + star(5) + star(2) + LOOK("sort") + HOME + LOOK("home"))
        self.assertEqual(self.starred(run, "sort"), {6: 1, 4: 2, 5: 3, 2: 4})
        self.assertEqual(self.titles(run, "home"), ["Gorse", "Elder", "Fir", "Cedar"])

    def test_without_its_star_a_piece_is_not_on_home(self):
        run = self.run_script(SORT + star(0) + star(0) + LOOK("sort") + HOME + LOOK("home"))
        self.assertEqual(self.starred(run, "sort"), {})
        self.assertNotIn("Ash", self.titles(run, "home"))

    def test_a_sixth_star_says_which_one_went(self):
        run = self.run_script(SORT + "".join(star(row) for row in range(6)) + LOOK("said") + "tap 240 60\n" + PAUSE + LOOK("after"))
        self.assertIn("Next holds five. Elder moved out.", run.said("said"))
        self.assertEqual(self.starred(run, "after"), {0: 1, 1: 2, 2: 3, 3: 4, 5: 5})

    def test_a_second_touch_drops_a_dropped_piece_again(self):
        drop = f"hold 240 {122 + 60} 900\nidle\ntap 240 {122 + 120 + 96}\n" + PAUSE  # the first row of the list
        for touch in (tick(0), star(0)):
            run = self.run_script(TILE + drop + "tap 430 95\n" + PAUSE + LOOK("before") + touch + LOOK("once") + touch + LOOK("twice"))
            self.assertIn("dropped", run.said("before"))
            self.assertNotIn("dropped", run.said("once"))
            self.assertIn("dropped", run.said("twice"))

    def test_read_takes_the_star(self):
        run = self.run_script(SORT + star(3) + tick(3) + LOOK("sort"))
        self.assertEqual((self.ticked(run, "sort"), self.starred(run, "sort")), ([3], {}))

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
