"""Home: files that don't open, and texts that are longer than their place."""

import json
import struct
import unittest
import zipfile
from datetime import datetime, timezone

from lampsim import CLOCK, Magazine, ReaderCase, book, dated, prose

HOME = "idle\nwait 500\n"
LOOK = "idle\nwait 500\nshot {0}\ntext {0}\n".format
CONTINUE = "tap 240 200\nidle\nwait 2000\n"
CLOSE_SENTENCE = "tap 240 60\nidle\nwait 500\n"
GO_HOME = "home_hold\nidle\nwait 800\n"
NOT_READABLE = "This file does not open, so send it again from your computer."


def broken_after_metadata(path):
    """The title and the author can still be read, the list of files that follows them can't."""
    with zipfile.ZipFile(path) as old:
        items = {name: old.read(name) for name in old.namelist()}
    with zipfile.ZipFile(path, "w") as new:
        for name, data in items.items():
            new.writestr(name, data.replace(b"</metadata>", b"</metadata><&broken"))


class DoesNotOpen(ReaderCase):
    def setUp(self):
        super().setUp()
        self.magazine = Magazine(self.card, issues=2, pieces=3)
        self.first = self.card / self.magazine.path("02", 1)[1:]

    def damage(self):
        whole = self.first.read_bytes()
        yield "cut", lambda: self.first.write_bytes(whole[:700])
        self.first.write_bytes(whole)
        yield "broken after its metadata", lambda: broken_after_metadata(self.first)

    def test_a_damaged_file_says_so_once_and_is_not_offered_again(self):
        title = "The price of a bridge"
        for name, make in self.damage():
            with self.subTest(file=name):
                make()
                run = self.run_script(
                    HOME + LOOK("home") + CONTINUE + LOOK("said") + CLOSE_SENTENCE + LOOK("after")
                    + CONTINUE + GO_HOME + LOOK("later") + "sleep\nwake\n" + LOOK("woke")
                )
                self.assertIn(title, run.said("home"))
                self.assertIn(NOT_READABLE, run.said("said"))
                self.assertIn("NEXT", run.said("said"), "Home is still there, below the sentence")
                for shot in ("after", "later"):
                    self.assertNotIn(title, run.said(shot))
                    self.assertNotIn(NOT_READABLE, run.said(shot))
                    self.assertIn("READ IT NOW", run.said(shot).replace("CONTINUE", "READ IT NOW"))
                self.assertIn(title, run.said("woke"), "after a start it is offered again: the file may be whole now")

    def test_a_file_that_is_repaired_comes_back(self):
        path, whole = self.magazine.path("02", 1), self.first.read_bytes()
        self.run_script(HOME + "sleep\n")
        with self.card_image() as files:
            files.replace(path, whole[:700])
        run = self.run_script("wake\n" + HOME + CONTINUE + LOOK("said") + "sleep\n", "--continue")
        self.assertIn(NOT_READABLE, run.said("said"))
        with self.card_image() as files:
            files.replace(path, whole)
        run = self.run_script("wake\n" + HOME + LOOK("home") + CONTINUE + LOOK("page"), "--continue")
        self.assertIn("The price of a bridge", run.said("home"))
        self.assertNotIn("NEXT", run.said("page"))


class LongTexts(ReaderCase):
    def ink_beside(self, run, shot, left, right):
        """The columns with ink outside of `left` and `right`, below the first line with its words at both edges."""
        glass = run.shot(shot)
        return [x for x in (*range(left), *range(right, 480)) if any(row[x] < 128 for row in glass[60:690])]

    def test_a_long_standfirst_ends_with_a_sentence(self):
        magazine = Magazine(self.card, issues=1, pieces=2)
        rows = magazine.pieces["01"]
        rows[0]["standfirst"] = "Salt was money. " + "Then the town built a bridge that nobody could pay for, " * 4
        magazine.write("01", {"version": 2, "key": "01", "pieces": rows})
        run = self.run_script(HOME + LOOK("home"))
        self.assertIn("Salt was money.", run.said("home"))
        self.assertNotIn("Then the town", run.said("home"))
        self.assertNotIn("…", run.said("home"))

    def test_a_long_standfirst_without_an_end_is_cut(self):
        magazine = Magazine(self.card, issues=1, pieces=2)
        rows = magazine.pieces["01"]
        rows[0]["standfirst"] = "Then the town built a bridge that nobody could pay for, " * 4
        magazine.write("01", {"version": 2, "key": "01", "pieces": rows})
        self.assertIn("…", self.run_script(HOME + LOOK("home")).said("home"))

    def test_a_word_wider_than_its_column_is_cut(self):
        word = "Donaudampfschifffahrtsgesellschaftskapitän"
        magazine = Magazine(self.card, issues=1, pieces=3)
        rows = magazine.pieces["01"]
        rows[0]["title"] = rows[1]["title"] = f"{word} und mehr dazu"
        magazine.write("01", {"version": 2, "key": "01", "pieces": rows})
        index = json.loads((magazine.folder / ".catalog/index.json").read_text())
        index["issues"][0]["lead"] = rows[0]["title"]
        magazine.write("index", index)
        issues = "tap 90 740\nidle\nwait 500\n"
        run = self.run_script(HOME + LOOK("home") + issues + LOOK("issues") + "tap 88 130\nidle\nwait 500\n" + LOOK("contents"))
        self.assertEqual(self.ink_beside(run, "home", 16, 464), [])
        self.assertEqual(self.ink_beside(run, "issues", 28, 452), [])
        self.assertEqual(self.ink_beside(run, "contents", 28, 452), [])
        for shot in ("home", "issues", "contents"):
            cut = [p["text"] for p in run.pieces(shot) if p["text"].startswith("Donau")]
            self.assertTrue(cut and all(text.endswith("…") for text in cut), (shot, cut))

    def test_the_names_at_the_bottom_are_whole_without_fonts(self):
        (self.card / ".fonts").rename(self.card.parent / "fonts")
        self.addCleanup(lambda: (self.card.parent / "fonts").rename(self.card / ".fonts"))
        Magazine(self.card, issues=2, pieces=2)
        for folder in ("Books", "Lessons"):
            book(self.card / folder / "A.epub", "A", [prose(2)])
        for night in ("", "home\nidle\nwait 1500\n"):
            with self.subTest(night=bool(night)):
                run = self.run_script(HOME + night + LOOK("home"))
                names = [p["text"] for p in run.pieces("home") if 715 < p["baseline"] < 745]
                self.assertEqual(sorted(names), ["Books", "Lessons", "Magazine"])


class ArticlesSentToTheReader(ReaderCase):
    """An app on the phone puts one EPUB file at a time into a folder. Only its date tells that it is new."""

    def test_files_that_the_reader_writes_have_the_date_of_today(self):
        self.run_script(HOME + "sleep\n")
        with self.card_image() as files:
            (_, *_), folder, _ = files.find("/.crosspoint/lamplight")
            stamps = {name: struct.unpack("<HH", entry[22:26]) for name, _, entry in files.entries(folder) if "json" in name}
        self.assertIn("sources.json", stamps)
        today = datetime.fromtimestamp(CLOCK, timezone.utc)
        for name, (time, date) in stamps.items():
            with self.subTest(file=name):
                self.assertEqual((1980 + (date >> 9), date >> 5 & 15, date & 31), (today.year, today.month, today.day))
                self.assertEqual(time >> 11, today.hour)

    def test_a_folder_of_articles_shows_the_newest_first(self):
        folder = self.card / "Articles"
        for title, age in (("Sent last year", 200), ("Sent today", 0), ("Sent last week", 7)):
            book(folder / f"{title}.epub", title, [prose(2)])
            dated(folder / f"{title}.epub", age)
        path = self.card / ".crosspoint" / "lamplight" / "sources.json"
        path.parent.mkdir(parents=True, exist_ok=True)
        source = {"id": "articles", "title": "Articles", "short_title": "Articles", "kind": "book", "folder": "/Articles"}
        path.write_text(json.dumps({"version": 1, "sources": [source]}))
        said = self.run_script(HOME + LOOK("home")).said("home")
        self.assertIn("2 new", said)
        order = [said.index(title) for title in ("Sent today", "Sent last week", "Sent last year")]
        self.assertEqual(order, sorted(order), said)


if __name__ == "__main__":
    unittest.main()
