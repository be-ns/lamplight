"""The page frame, and what a page looks like when font files are missing or broken."""

import shutil
import unittest

from lampsim import OPEN_FIRST_BOOK, NEXT_PAGE, ReaderCase, book

LINE = "She read on by the <i>light</i> of the lamp, which grew <b>warmer</b> as the house went quiet. "
GRID = list(range(62, 709, 34))  # 20 lines


class Page(ReaderCase):
    def setUp(self):
        super().setUp()
        book(self.card / "Books" / "A.epub", "A", ["".join(f"<p>{LINE * n}</p>" for n in (12, 5, 7, 3, 20) * 6)])

    def pages(self):
        return self.run_script(
            OPEN_FIRST_BOOK + NEXT_PAGE + "text day\nshot day\nhome\nidle\nwait 2000\ntext night\nshot night\n"
            "home\nidle\nwait 2000\nshot again\n"
        )

    def baselines(self, words):
        return sorted({word["baseline"] for word in words})

    def font(self, family, style):
        return self.card / ".fonts" / family / f"{family}-{style}.ttf"

    def assertWholePage(self, words):
        self.assertEqual(self.baselines(words), GRID)
        self.assertGreaterEqual(min(word["x"] for word in words), 28)
        text = " ".join(word["text"] for word in words)
        for word in ("light", "lamp,", "warmer"):
            self.assertIn(word, text)

    def test_twenty_lines_on_the_grid_by_day_and_night(self):
        run = self.pages()
        self.assertWholePage(run.text("day"))
        self.assertWholePage(run.text("night"))
        places = [[(w["x"], w["baseline"], w["text"]) for w in run.text(name)] for name in ("day", "night")]
        self.assertEqual(*places, "the page keeps every word in its place")
        self.assertTrue(run.shot("day") != run.shot("night"), "Night is darker ink")

    def test_a_night_cut_with_a_missing_or_damaged_style_is_not_used(self):
        """One cut for every word of the page, so the page looks as it does without a Night cut."""
        night = self.card / ".fonts" / "LamplightNight"
        night.rename(self.card / "aside")
        without = self.pages().shot("night")
        (self.card / "aside").rename(night)
        self.assertTrue(self.pages().shot("night") != without, "a whole Night cut is used")
        for style in ("Italic", "Bold", "Regular"):
            font = self.font("LamplightNight", style)
            whole = font.read_bytes()
            for name, damage in (("missing", font.unlink), ("damaged", lambda: font.write_bytes(b"not a font" * 999))):
                with self.subTest(style=style, file=name):
                    damage()
                    self.assertSameShot(self.pages().shot("night"), without)
            font.write_bytes(whole)

    def test_a_day_cut_that_does_not_fit_is_read_from_the_card(self):
        with self.font("LamplightDay", "Regular").open("ab") as font:
            font.write(bytes(1024 * 1024))
        run = self.pages()
        for name in ("day", "night"):
            self.assertWholePage(run.text(name))
        self.assertSameShot(run.shot("day"), run.shot("again"))

    def test_without_lamplight_fonts_there_is_still_a_page(self):
        shutil.rmtree(self.card / ".fonts")
        run = self.pages()
        for name in ("day", "night"):
            self.assertGreater(len(run.text(name)), 60)
            self.assertLessEqual(max(self.baselines(run.text(name))), 708)


if __name__ == "__main__":
    unittest.main()
