"""The page frame, and what a page looks like when font files are missing or broken."""

import shutil
import unittest

from lampsim import OPEN_FIRST_BOOK, NEXT_PAGE, ReaderCase, book, png

LINE = "She read on by the <i>light</i> of the lamp, which grew <b>warmer</b> as the house went quiet. "
GRID = list(range(62, 709, 34))  # 20 lines
FOLIO = 780  # the line below them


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
        self.assertEqual(self.baselines(words), [*GRID, FOLIO])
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
            # A file that was not copied to its end still opens, but has lost some of its letters.
            for name, damage in (
                ("missing", font.unlink),
                ("damaged", lambda: font.write_bytes(b"not a font" * 999)),
                ("cut short", lambda: font.write_bytes(whole[: len(whole) // 3])),
            ):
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

    def test_a_day_cut_that_is_cut_short_is_not_used(self):
        font = self.font("LamplightDay", "Regular")
        whole = font.read_bytes()
        font.write_bytes(whole[: len(whole) // 3])
        shots = lambda run: (run.shot("day"), run.shot("night"))
        damaged = shots(self.pages())
        shutil.rmtree(font.parent)
        for got, wanted in zip(damaged, shots(self.pages())):
            self.assertSameShot(got, wanted)

    def test_without_lamplight_fonts_there_is_still_a_page(self):
        shutil.rmtree(self.card / ".fonts")
        run = self.pages()
        for name in ("day", "night"):
            self.assertGreater(len(run.text(name)), 60)
            *lines, folio = self.baselines(run.text(name))
            self.assertLessEqual(max(lines), GRID[-1])
            self.assertEqual(folio, FOLIO)


class Characters(ReaderCase):
    """What the fonts have no picture for."""

    def shots(self, mark, body):
        book(self.card / "Books" / "A.epub", f"One{mark}—two", [body])
        run = self.run_script(
            "idle\ntap 240 418\nidle\nshot library\ntap 240 200\nidle\nwait 2000\nshot page\n"
            "home\nidle\nwait 2000\nshot night\n"
        )
        return {name: run.shot(name) for name in ("library", "page", "night")}

    def test_characters_without_a_picture_leave_no_box(self):
        text = "<h2>Up{0}—down</h2>" + "<p>She read{0}—by the <i>light{0}</i>—of the lamp{0}, which{0} grew warm.</p>" * 5
        for fonts in ("Lamplight", "built in"):
            if fonts == "built in":
                shutil.rmtree(self.card / ".fonts")
            plain = self.shots("", text.format(""))
            for mark in ("\u2060", "\u200e", "\u200d", "\ufeff", "\ufe0e"):
                with self.subTest(fonts=fonts, mark=hex(ord(mark))):
                    marked = self.shots(mark, text.format(mark))
                    for name in plain:
                        with self.subTest(shot=name):
                            self.assertSameShot(marked[name], plain[name])

    def test_a_no_break_hyphen_looks_like_a_hyphen(self):
        text = "<p>A well{}known lamp.</p>"
        self.assertSameShot(self.shots("", text.format("\u2011"))["page"], self.shots("", text.format("-"))["page"])


class Links(ReaderCase):
    def test_a_link_opens_the_page_that_shows_what_it_names(self):
        """Headings and pictures can move to the next page after their place was noted."""
        parts, count = "", 6
        for i in range(count):
            parts += f"<p>{LINE * (5 + i)}</p>" * 3
            parts += f'<h2 id="h{i}">Heading{i}</h2><figure id="f{i}"><img src="p.png"/><figcaption>Caption{i} {LINE}</figcaption></figure>'
        links = "".join(f'<p><a href="c1.xhtml#{kind}{i}">Go{kind}{i}</a></p>' for i in range(count) for kind in "hf")
        # A first file of under 1,000 bytes counts as a cover, and the book opens after it (Folio.h).
        links += f"<p>{LINE * 6}</p>"
        book(self.card / "Books" / "A.epub", "A", [links, parts], {"p.png": png(300, 240, lambda x, y: 128)})
        places = {w["text"]: w for w in self.run_script(OPEN_FIRST_BOOK + "text links\n").text("links")}
        for i in range(count):
            for kind, name in (("h", "Heading"), ("f", "Caption")):
                with self.subTest(link=f"{name}{i}"):
                    word = places[f"Go{kind}{i}"]
                    run = self.run_script(OPEN_FIRST_BOOK + f"tap {word['x'] + 15} {word['baseline'] - 8}\nidle\nwait 2000\ntext there\n")
                    # Section headings show in capitals.
                    shown = f"{name}{i}".upper() if kind == "h" else f"{name}{i}"
                    self.assertIn(shown, " ".join(w["text"] for w in run.text("there")))


if __name__ == "__main__":
    unittest.main()
