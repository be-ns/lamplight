"""Issues, Contents and Topics: what a list says about each piece, and what it does when it is touched."""

import json
import unittest

from lampsim import ReaderCase, book

PROSE = "<p>" + "She read on by the light of the lamp, which grew warmer as the house went quiet. " * 12 + "</p>"
LONG_NAMES = "Benjamina Stubbing and Maximilian Tabarrok"

HOME = "idle\nwait 1000\n"
ISSUES = HOME + "tap 90 740\nidle\nwait 300\n"
NEWEST = "tap 88 130\nidle\nwait 300\n"
BACK = "drag 100 400 400 400 150\nidle\nwait 300\n"
READ_ON = "drag 400 400 120 400 150\nidle\nwait 500\n"


def look(name):
    return f"shot {name}\ntext {name}\n"


def row(number):
    """The middle of a row in Contents, counted from 0."""
    return 182 + 120 * number


def drop(number):
    top = 122 + 120 * number
    menu = top + 120 if number < 4 else top - 128
    return f"hold 240 {row(number)} 900\nidle\ntap 240 {menu + 96}\nidle\nwait 300\n"


class Lists(ReaderCase):
    def magazine(self, issues, files=True):
        """issues: {key: [(title, author)]}, newest first. A key that is not a number is also its kind."""
        folder = self.card / "Works in Progress"
        (folder / ".catalog").mkdir(parents=True)
        index = []
        for key, pieces in issues.items():
            rows = []
            for i, (title, author) in enumerate(pieces):
                rows.append(
                    {
                        "file": f"{i + 1:02d}.epub",
                        "title": title,
                        "author": author,
                        "topic": "Cities",
                        "words": 4600,
                        "published": f"2026-0{i + 1}-05",
                        "added": "2026-06-01",
                        "shelf": "back",
                    }
                )
                if files:
                    book(folder / key / f"{i + 1:02d}.epub", title, [PROSE, PROSE * 8], author=author)
            (folder / ".catalog" / f"{key}.json").write_text(json.dumps({"version": 2, "key": key, "pieces": rows}))
            kind = "issue" if key.isdigit() else key.rstrip("0123456789")
            index.append(
                {
                    "key": key,
                    "kind": kind,
                    "label": f"Issue {key}" if kind == "issue" else f"The {key} one",
                    "numeral": key if kind == "issue" else "",
                    "pieces": len(rows),
                    "year": 2026,
                    "lead": pieces[0][0],
                }
            )
        (folder / ".catalog" / "index.json").write_text(json.dumps({"version": 2, "issues": index}))

    def rows(self, run, shot):
        """The text of each row in Contents, by baseline: first the time, then title and byline."""
        lines = [p for p in run.text(shot) if 122 < p["baseline"] < 722 and p["text"]]
        return [[p for p in lines if 0 < p["baseline"] - 122 - 120 * i < 120] for i in range(5)]

    def words(self, run, shot):
        return [p["text"] for p in run.text(shot)]

    def titles(self, run, shot):
        return [next((p["text"] for p in found if p["x"] == 116), None) for found in self.rows(run, shot)]

    def assertBlank(self, glass, x, y, w, h):
        self.assertEqual([p for line in glass[y : y + h] for p in line[x : x + w] if p < 128], [])

    def test_a_dropped_book_stays_at_the_end(self):
        for name in ("Ash", "Birch", "Cedar"):
            book(self.card / "Books" / f"{name}.epub", name, [PROSE] * 2)
        books = HOME + "tap 240 740\nidle\nwait 300\n"
        run = self.run_script(
            books + look("before") + drop(0) + look("dropped") + BACK + books + look("again")
            # Opening it brings it back.
            + f"tap 240 {row(2)}\nidle\nwait 2000\n" + READ_ON + "home_hold\nidle\nwait 500\n" + look("home")
        )
        self.assertEqual(self.titles(run, "before"), ["Ash", "Birch", "Cedar", None, None])
        # At once where it was, so that a wrong touch is seen and can be taken back.
        self.assertEqual(self.titles(run, "dropped"), ["Ash", "Birch", "Cedar", None, None])
        self.assertIn("Nobody, dropped", [p["text"] for p in self.rows(run, "dropped")[0]])
        self.assertEqual(self.titles(run, "again"), ["Birch", "Cedar", "Ash", None, None])
        self.assertIn("Nobody, dropped", [p["text"] for p in self.rows(run, "again")[2]])
        self.assertIn("3 here", self.words(run, "again"))
        self.assertIn("Ash", self.words(run, "home"))

    def test_read_next_brings_a_dropped_piece_back(self):
        self.magazine({"26": [("Alder", "A"), ("Beech", "B"), ("Cherry", "C")]})
        run = self.run_script(
            ISSUES + NEWEST + drop(0) + look("dropped")
            + f"hold 240 {row(0)} 900\nidle\ntap 240 {row(0) + 90}\nidle\nwait 300\n" + look("back") + HOME + "home_hold\n" + HOME
            + look("home")
        )
        self.assertIn("dropped", " ".join(self.words(run, "dropped")))
        self.assertNotIn("dropped", " ".join(self.words(run, "back")))
        self.assertEqual(self.titles(run, "back")[:3], ["Alder", "Beech", "Cherry"])
        self.assertIn("Alder", self.words(run, "home"))

    def test_one_special_issue_opens_as_that_issue(self):
        pieces = [("Alder", "A"), ("Beech", "B"), ("Cherry", "C")]
        special = ISSUES + "tap 100 730\nidle\nwait 300\n" + look("special")
        self.magazine({"26": [("Lead", "L")], "special": pieces})
        run = self.run_script(special)
        self.assertEqual(self.titles(run, "special"), ["Alder", "Beech", "Cherry", None, None])
        self.assertIn("The special one", self.words(run, "special"))

    def test_two_special_issues_are_one_list_newest_first(self):
        self.magazine({"26": [("Lead", "L")], "special1": [("Alder", "A"), ("Beech", "B")], "special": [("Cherry", "C")]})
        index = self.card / "Works in Progress/.catalog/index.json"
        index.write_text(index.read_text().replace('"kind": "special1"', '"kind": "special"'))
        run = self.run_script(ISSUES + "tap 100 730\nidle\nwait 300\n" + look("special"))
        self.assertEqual(self.titles(run, "special"), ["Beech", "Alder", "Cherry", None, None])
        self.assertIn("Special", self.words(run, "special"))

    def test_the_state_is_never_cut(self):
        self.magazine({"26": [("Alder", LONG_NAMES), ("Beech", LONG_NAMES)]})
        read = f"tap 240 {row(0)}\nidle\nwait 2000\n" + READ_ON + "home_hold\nidle\nwait 500\n"
        run = self.run_script(ISSUES + NEWEST + read + ISSUES + NEWEST + drop(1) + look("contents"))
        for found, state in zip(self.rows(run, "contents"), ("reading", "dropped")):
            byline = found[1]["text"]
            self.assertTrue(byline.startswith("Benjamina Stubbing") and byline.endswith("…, " + state), byline)

    def test_issues_forgets_the_mark_of_what_was_dropped(self):
        self.magazine({"26": [("Alder", "A"), ("Beech", "B")], "25": [("Cherry", "C")]})
        read = f"tap 240 {row(0)}\nidle\nwait 2000\n" + READ_ON + "home_hold\nidle\nwait 500\n"
        run = self.run_script(
            ISSUES + NEWEST + read + ISSUES + look("read") + NEWEST + drop(0) + BACK + look("dropped")
        )
        self.assertLess(run.shot("read")[184][88], 128)
        self.assertBlank(run.shot("dropped"), 84, 180, 9, 9)

    def test_a_slow_press_opens_where_there_is_no_menu(self):
        self.magazine({"26": [("Alder", "A")]})
        run = self.run_script(
            HOME + "hold 90 740 900\nidle\nwait 300\n" + look("issues") + "hold 88 130 900\nidle\nwait 300\n"
            + look("contents") + f"hold 240 {row(0)} 900\nidle\n" + look("menu")
        )
        self.assertIn("Topics", self.words(run, "issues"))
        self.assertIn("Issue 26", self.words(run, "contents"))
        self.assertIn("Read next", self.words(run, "menu"))

    def test_issues_tells_when_there_are_older_ones(self):
        for count, place in ((26, None), (27, "1 of 2")):
            with self.subTest(issues=count):
                self.setUp()
                self.magazine({str(n): [("Alder", "A")] for n in range(count + 10, 10, -1)}, files=False)
                run = self.run_script(ISSUES + look("one") + "key down\nidle\n" + look("two"))
                words = self.words(run, "one")
                self.assertEqual([w for w in words if " of " in w], [place] if place else [])
                if place:
                    self.assertIn("2 of 2", self.words(run, "two"))

    def test_time_and_title_stand_on_the_same_baselines(self):
        self.magazine(
            {"26": [("Alder", "A. Pen"), ("How a town forgot the way to build its own stairs", "A. Pen"), ("Cherry", "")]}
        )
        run = self.run_script(HOME + look("home") + ISSUES + NEWEST + look("contents"))
        next_up = [p for p in run.text("home") if 440 < p["baseline"] < 640]
        rows = [*self.rows(run, "contents")[:3], [p for p in next_up if p["baseline"] < 540], next_up[-3:]]
        for found in rows:
            number, unit = (p["baseline"] for p in found if p["x"] < 98)
            text = [p["baseline"] for p in found if p["x"] == 116]
            # The third row has a title of one line and no author: the unit still hangs one line below.
            self.assertEqual((text + [number + 32])[:2], [number, unit])

    def test_a_title_gets_smaller_before_it_loses_its_end(self):
        title = "Do people prefer traditional architecture?"
        self.magazine({"26": [(title, "A. Pen"), (title + " And seven more questions", "A. Pen")]})
        run = self.run_script(ISSUES + NEWEST + look("contents"))
        first, second = ([p for p in found if p["x"] == 116] for found in self.rows(run, "contents")[:2])
        self.assertEqual(" ".join(p["text"] for p in first[:2]), title)
        self.assertTrue(second[1]["text"].endswith("…"), "two lines are the most")

    def test_a_cut_never_ends_on_a_small_word(self):
        title = "What a village by the sea wrote down of the great storm of 1703"
        self.magazine({"26": [(title, "Benjamina Arrow-Stubbing and Maximilian Tabarrok")]})
        run = self.run_script(ISSUES + NEWEST + look("contents"))
        for line in [p["text"] for p in self.rows(run, "contents")[0] if p["text"].endswith("…")]:
            self.assertNotIn(line.rstrip("…").split()[-1], ("a", "and", "by", "of", "the"), line)
        self.assertIn("Benjamina Arrow-Stubbing…", self.words(run, "contents"))

    def test_a_long_lead_is_whole_beside_the_newest_issue(self):
        title = "Why the harbor of Lindholm needed a second lighthouse"
        self.magazine({"26": [(title, "A. Pen")], "25": [("Beech", "B. Pen")]})
        run = self.run_script(ISSUES + look("issues"))
        lead = [p for p in run.text("issues") if p["x"] == 166 and 110 < p["baseline"] < 200]
        self.assertEqual(" ".join(p["text"] for p in lead), title)

    def test_a_file_that_cannot_be_opened_says_so_on_this_screen(self):
        self.magazine({"26": [("Alder", "A"), ("Beech", "B"), ("Cherry", "C"), ("Damson", "D")]})
        folder = self.card / "Works in Progress/26"
        (folder / "01.epub").unlink()
        (folder / "02.epub").write_bytes((folder / "02.epub").read_bytes()[:900])
        (folder / "03.epub").write_bytes(b"")
        script = ISSUES + NEWEST
        for i in range(3):
            script += f"tap 240 {row(i)}\nidle\nwait 1500\n{look(f'said{i}')}tap 240 60\nidle\n"
        run = self.run_script(script + look("after") + f"tap 240 {row(3)}\nidle\nwait 2000\n" + look("page"))
        for i, reason in enumerate(("is not on the card", "does not open", "does not open")):
            said = " ".join(self.words(run, f"said{i}"))
            self.assertIn(f"This file {reason}, so send it again from your computer.", said)
            self.assertIn("Alder", said)
        self.assertEqual(self.titles(run, "after")[:4], ["Alder", "Beech", "Cherry", "Damson"])
        self.assertIn("warmer", " ".join(self.words(run, "page")))


if __name__ == "__main__":
    unittest.main()
