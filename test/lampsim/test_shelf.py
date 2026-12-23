"""What the reader leaves on the card for the shelf: a piece's place, and whether it is finished."""

import json
import struct
import unittest

from lampsim import NEXT_PAGE, OPEN_FIRST_BOOK, ReaderCase, book

STATES = ".crosspoint/lamplight/states.json"
OPEN_IN_CROSSPOINT = "idle\ntap 240 418\nidle\ntap 240 200\nidle\nwait 2000\n"  # from its own home, by its list of files


class Shelf(ReaderCase):
    def setUp(self):
        super().setUp()
        book(self.card / "Books" / "A.epub", "A", ["<p>The first of two pages.</p>", "<p>And the last one.</p>"])

    def place(self, run):
        """File, page and pages, as progress.bin keeps them. After the end the file is the number of files."""
        (path,) = (run.out / "card-changes" / ".crosspoint").glob("epub_*/progress.bin")
        return struct.unpack("<HHH", path.read_bytes()[:6])

    def finished(self, run):
        path = run.out / "card-changes" / STATES
        items = json.loads(path.read_text())["items"] if path.exists() else []
        return [item["path"] for item in items if item["state"] == "finished"]

    def test_a_piece_is_finished_when_its_last_page_is_turned(self):
        run = self.run_script(OPEN_FIRST_BOOK + NEXT_PAGE + "text last\nhome_hold\nidle\nwait 1000\n")
        self.assertIn("last", [word["text"] for word in run.text("last")])
        self.assertEqual(self.place(run), (1, 0, 1))
        self.assertEqual(self.finished(run), [])
        run = self.run_script(OPEN_FIRST_BOOK + NEXT_PAGE + NEXT_PAGE + "home_hold\nidle\nwait 1000\n")
        self.assertEqual(self.place(run)[0], 2)
        self.assertEqual(self.finished(run), ["/Books/A.epub"])

    def test_it_stays_finished_after_sleep_on_the_end_screen(self):
        asleep = OPEN_FIRST_BOOK + NEXT_PAGE + NEXT_PAGE + "sleep\nwait 1000\n"
        self.assertEqual(self.finished(self.run_script(asleep)), ["/Books/A.epub"])
        run = self.run_script(asleep + "wake\nidle\nwait 2500\ntext awake\nhome_hold\nidle\nwait 1000\n")
        self.assertIn("last", [word["text"] for word in run.text("awake")], "a finished piece wakes on its last page")
        self.assertEqual(self.finished(run), ["/Books/A.epub"])

    def test_safe_mode_keeps_the_end_of_crosspoint(self):
        crashes = "idle\nwait 500\ncrash\n" * 3 + "idle\nwait 1500\ntap 240 700\nidle\nwait 1000\n"
        run = self.run_script(crashes + OPEN_IN_CROSSPOINT + NEXT_PAGE + "text last\nhome_hold\nidle\nwait 1000\ntext home\n")
        self.assertIn("last", [word["text"] for word in run.text("last")])
        self.assertIn("100%", [word["text"] for word in run.text("home")])
        self.assertEqual(self.place(run)[0], 2)


if __name__ == "__main__":
    unittest.main()
