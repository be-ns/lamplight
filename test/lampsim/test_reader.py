"""The reading screen: section headings, notes at the foot of the page, passages, the toolbar, touch areas and keys."""

import unittest
import zipfile

from lampsim import NEXT_PAGE, OPEN_FIRST_BOOK, ReaderCase, book, png

LINE = "She read on by the light of the lamp, which grew warmer as the house went quiet. "
GRID = list(range(62, 709, 34))  # 20 lines
LEFT, RIGHT = 28, 452
SHORT_RULE = 96
PAUSE = "idle\nwait 1000\n"
TOOLBAR = "tap 240 400\n" + PAUSE
KEEP, LOOK_UP = "tap 120 755\n" + PAUSE, "tap 340 755\n" + PAUSE
EPUB = 'xmlns:epub="http://www.idpf.org/2007/ops"'


def tap(x, y):
    return f"tap {x} {y}\n" + PAUSE


def prose(paragraphs, sentences=4):
    return f"<p>{(LINE * sentences).strip()}</p>" * paragraphs


def article(path, body, sections):
    """An article as press makes it: an opener, then the text, with its sections in the table of contents."""
    book(path, "A", ["<h1>A lamp</h1>", body])
    with zipfile.ZipFile(path) as old:
        files = {name: old.read(name).decode() for name in old.namelist()}
    files["o/nav.xhtml"] = files["o/nav.xhtml"].replace(
        "</ol>", "".join(f'<li><a href="c1.xhtml#{name}">{name}</a></li>' for name in sections) + "</ol>"
    )
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as new:
        for name, text in files.items():
            for ours, theirs in (("c0.xhtml", "opener.xhtml"), ("c1.xhtml", "text.xhtml")):
                name, text = name.replace(ours, theirs), text.replace(ours, theirs)
            new.writestr(name, text)


class Reader(ReaderCase):
    def read(self, script, *chapters, **more):
        book(self.card / "Books" / "A.epub", "A", list(chapters), **more)
        return self.run_script(OPEN_FIRST_BOOK + script)

    def lines(self, run, name):
        """The words of the page by baseline, without the folio."""
        found = {}
        for word in run.text(name):
            if word["baseline"] <= GRID[-1]:
                found.setdefault(word["baseline"], []).append(word["text"])
        return {baseline: " ".join(words) for baseline, words in found.items()}

    def said(self, run, name):
        return " ".join(word["text"] for word in run.text(name))

    def rules(self, shot, top=40, bottom=720):
        """Where a rule of 96 px starts at the left edge of the text."""
        rows = shot[top:bottom]
        full = lambda row: max(row[LEFT : LEFT + SHORT_RULE]) == 0 and row[LEFT + SHORT_RULE] == 255 == row[LEFT - 1]
        return [top + y for y, row in enumerate(rows) if full(row)]


class Headings(Reader):
    def test_a_section_starts_with_a_rule_and_an_empty_line(self):
        run = self.read(
            "text day\nshot day\nhome\nidle\nwait 2000\ntext night\nshot night\n",
            prose(2, 3) + "<h2>The second part</h2>" + prose(4),
        )
        for name in ("day", "night"):
            lines = self.lines(run, name)
            heading = next(y for y, line in lines.items() if line == "THE SECOND PART")
            self.assertIn(heading, GRID)
            self.assertNotIn(heading - 34, lines)
            self.assertIn(heading - 68, lines)
            self.assertIn(heading + 34, lines)
            self.assertEqual(self.rules(run.shot(name)), [heading - 28])
            self.assertEqual(min(w["x"] for w in run.text(name) if w["baseline"] == heading), LEFT)

    def test_the_heading_of_a_chapter_keeps_the_look_of_the_book(self):
        run = self.read("text page\nshot page\n", "<h2>Chapter one</h2>" + prose(3))
        self.assertIn("Chapter one", self.lines(run, "page").values())
        self.assertEqual(self.rules(run.shot("page")), [])


    def test_the_sections_of_an_article_run_on(self):
        body = prose(1, 2) + '<h2 id="one">One</h2>' + prose(1, 2) + '<h2 id="two">Two</h2>' + prose(1)
        article(self.card / "Books" / "A.epub", body, ["one", "two"])
        run = self.run_script(OPEN_FIRST_BOOK + NEXT_PAGE + "text page\nshot page\n")
        lines = self.lines(run, "page")
        self.assertIn("ONE", lines.values())
        self.assertIn("TWO", lines.values())
        self.assertEqual(len(self.rules(run.shot("page"))), 2)


class Notes(Reader):
    """Marks are a dagger, a double dagger, then numbers. The note stands at the foot of its page, or a tap opens it."""

    @staticmethod
    def mark(number, href="#n{}"):
        return f'<a epub:type="noteref" {EPUB} href="{href.format(number)}">{number}</a>'

    @staticmethod
    def aside(number, words):
        return f'<aside epub:type="footnote" {EPUB} id="n{number}"><p>{words}</p></aside>'

    def test_a_note_stands_at_the_foot_of_the_page(self):
        text = prose(1) + f"<p>The lamp was lit.{self.mark(1)} Nobody saw it.</p>" + prose(6)
        run = self.read(
            f"text day\nshot day\nhome\nidle\nwait 2000\ntext night\nshot night\n{NEXT_PAGE}text next\nshot next\n",
            text + self.aside(1, "By the keeper."),
        )
        for name in ("day", "night"):
            self.assertIn("lit.\u2020", self.said(run, name).replace(" \u2020", "\u2020"))
            self.assertEqual(self.lines(run, name)[708], "\u2020 By the keeper.")
            self.assertEqual(self.rules(run.shot(name)), [708 - 28])
        # The light does not move a word, and the note is not said again in the text.
        places = lambda name: [(w["x"], w["baseline"], w["text"]) for w in run.text(name) if w["baseline"] <= 708]
        self.assertEqual(places("day"), places("night"))
        self.assertNotIn("keeper", self.said(run, "next"))

    def test_marks_and_endnotes_of_a_press_article(self):
        raised = lambda n: f'<sup><a href="#n{n}">{n}</a></sup>'
        run = self.read(
            "text page\nshot page\n",
            f"<p>One.{raised(1)} Two.{raised(2)} Three.{raised(3)}</p>"
            + prose(6)
            + '<h2>Notes</h2><ol><li id="n1">First, see <em>Log</em>.</li>'
            + '<li id="n2">Second.</li><li id="n3">Third.</li></ol>',
        )
        lines = self.lines(run, "page")
        self.assertEqual(lines[708 - 56], "\u2020 First, see Log .")
        self.assertEqual(lines[708 - 28], "\u2021 Second.")
        self.assertEqual(lines[708], "Third.")
        self.assertIn("3 Third.", self.said(run, "page"))
        self.assertEqual(self.rules(run.shot("page")), [708 - 56 - 28])

    def endnotes(self, second):
        """Two chapters and a file of notes, as Standard Ebooks makes them."""
        mark = lambda n: self.mark(n, "c1.xhtml#note-{}")
        note = lambda n, words: (
            f'<li id="note-{n}" epub:type="endnote"><p>{words} '
            f'<a href="c0.xhtml#noteref-{n}" epub:type="backlink">\u21a9</a></p></li>'
        )
        chapter = f"<h2>I</h2><p>A storm.{mark(1)} It rose.</p><p>Later.{mark(2)}</p>" + prose(8)
        return chapter, f"<div {EPUB}><h2>Endnotes</h2><ol>{note(1, 'In 1852.')}{note(2, second)}</ol></div>"

    def test_notes_in_another_file(self):
        run = self.read("text page\nshot page\n", *self.endnotes("A second storm."))
        lines = self.lines(run, "page")
        self.assertEqual((lines[680], lines[708]), ("\u2020 In 1852.", "\u2021 A second storm."))

    def test_a_long_note_opens_with_a_tap_and_leads_back(self):
        chapters = self.endnotes("A long one. " + LINE * 14)
        run = self.read("text page\n", *chapters)
        self.assertEqual(self.lines(run, "page")[708], "\u2020 In 1852.")
        mark = next(w for w in run.text("page") if w["text"] == "\u2021")
        back = tap(240, 775)
        follow = tap(mark["x"] + 4, mark["baseline"] - 10)
        run = self.read(
            f"shot page\n{follow}text note\n{NEXT_PAGE}text more\n{back}shot again\n"
            # The way back is still there after a sleep.
            f"{follow}sleep\nwait 5000\nwake\n{PAUSE}wait 2000\ntext woken\n{back}shot third\n",
            *chapters,
        )
        for name in ("note", "woken"):
            self.assertIn("A long one.", self.said(run, name))
            self.assertIn("Back to your page", self.said(run, name))
        self.assertIn("Back to your page", self.said(run, "more"))
        self.assertSameShot(run.shot("page"), run.shot("again"))
        self.assertSameShot(run.shot("page"), run.shot("third"))

    def test_who_reads_on_from_a_link_is_not_sent_back(self):
        first = '<p><a href="c1.xhtml#start">To the second chapter</a></p>' + prose(9)
        chapters = [first, '<p id="start">Here.</p>' + prose(30)]
        run = self.read(tap(100, 55) + "text there\n" + NEXT_PAGE * 3 + "text on\n", *chapters)
        self.assertIn("Back to your page", self.said(run, "there"))
        self.assertNotIn("Back to your page", self.said(run, "on"))

    def test_a_tall_picture_after_a_note_keeps_its_size(self):
        picture = png(400, 640, lambda x, y: 0 if x % 8 < 4 else 255)
        body = f"<p>The lamp.{self.mark(1)}</p>" + '<p><img src="tall.png" alt=""/></p>' + self.aside(1, "Short.")
        run = self.read(f"shot first\n{NEXT_PAGE}shot second\n", body, files={"tall.png": picture})
        rows = [row for row in run.shot("second")[:740] if sum(v < 128 for v in row) > 150]
        self.assertEqual(len(rows), 640)


class Passages(Reader):
    """Hold a word and drag, then Keep."""

    SELECT = "drag2 110 220 300 290 700 600\n" + PAUSE
    MORE = TOOLBAR + tap(380, 730)

    @staticmethod
    def bar(shot):
        return [y for y, row in enumerate(shot) if row[13] == 255 and max(row[14:17]) == 0 and row[17] == 255]

    @staticmethod
    def dots(shot):
        """Black dots alone in white, 4 px from the next one in the row."""
        alone = lambda y, x: shot[y][x] == 0 and all(
            shot[y + a][x + b] == 255 for a, b in ((0, 1), (0, -1), (1, 0), (-1, 0))
        )
        return sum(alone(y, x) and shot[y][x + 4] == 0 for y in range(40, 720) for x in range(LEFT, RIGHT - 4))

    def test_hold_and_drag_selects_a_passage_and_keep_marks_it(self):
        run = self.read(
            f"shot page\n{self.SELECT}text selected\nshot selected\n{KEEP}shot kept\nhome\nidle\nwait 2000\nshot night\n",
            prose(12),
        )
        self.assertIn("Keep", self.said(run, "selected"))
        self.assertIn("Look up", self.said(run, "selected"))
        kept = run.file("My Clippings.txt").decode()
        self.assertIn("read on by the light of the lamp, which grew warmer as the house went quiet. She", kept)
        # Three lines have a bar at their side, by day also dots behind the words.
        for name in ("kept", "night"):
            bar = self.bar(run.shot(name))
            self.assertTrue(196 <= bar[0] <= 212 and 290 <= bar[-1] <= 312, (bar[0], bar[-1]))
            self.assertEqual(bar, list(range(bar[0], bar[-1] + 1)))
        self.assertGreater(self.dots(run.shot("kept")), 300)
        self.assertEqual(self.dots(run.shot("night")), 0)
        # No flash of 1.5 s, neither to select nor to keep.
        for first, last in (("page", "selected"), ("selected", "kept")):
            for refresh in run.between(first, last):
                self.assertLessEqual(refresh["nominal_ms"], 500, refresh)

    def test_a_kept_passage_is_in_the_list_and_survives_a_restart(self):
        run = self.read(f"{self.SELECT}{KEEP}shot kept\n{self.MORE}{tap(240, 520)}text list\n", prose(12))
        self.assertIn("read on by the light", self.said(run, "list"))
        kept = run.shot("kept")
        # The power is cut and comes back.
        run = self.run_script(f"{PAUSE}{tap(240, 200)}wait 1000\nshot page\n", "--continue")
        self.assertSameShot(run.shot("page"), kept)


class Touch(Reader):
    """Left third: back. The rest: forward. The center: the sheet. Then swipes, edges and keys. In all orientations."""

    PAGES = 5

    @staticmethod
    def place(turn, x, y):
        """A place on the page, in parts of its width and height, on the upright screen."""
        width, height = (800, 480) if turn % 2 else (480, 800)
        x, y = int(x * width), int(y * height)
        return {0: (x, y), 1: (y, 799 - x), 2: (479 - x, 799 - y), 3: (479 - y, x)}[turn]

    def press(self, turn, x, y):
        return tap(*self.place(turn, x, y))

    def slide(self, turn, start, end, ms=200):
        (x1, y1), (x2, y2) = self.place(turn, *start), self.place(turn, *end)
        return f"drag {x1} {y1} {x2} {y2} {ms}\n" + PAUSE

    def test_touches_and_keys(self):
        text = "".join(f"<p>Paragraph {i}. {LINE * 2}</p>" for i in range(40))
        for turn in range(4):
            with self.subTest(orientation=turn):
                self.settings(orientation=turn)
                # Upside down, the key that is above is still the one that goes back.
                above, below = ("down", "up") if turn == 2 else ("up", "down")
                forward = {
                    "right": self.press(turn, 0.9, 0.5),
                    "upper right": self.press(turn, 0.9, 0.1),
                    "above the center": self.press(turn, 0.4, 0.1),
                    "below the center": self.press(turn, 0.6, 0.9),
                    "swipe left": self.slide(turn, (0.8, 0.5), (0.2, 0.5)),
                    "key below": f"key {below}\n" + PAUSE,
                }
                back = {
                    "left": self.press(turn, 0.1, 0.5),
                    "upper left": self.press(turn, 0.3, 0.1),
                    "lower left": self.press(turn, 0.2, 0.9),
                    "swipe right": self.slide(turn, (0.2, 0.5), (0.8, 0.5)),
                    "key above": f"key {above}\n" + PAUSE,
                }
                script = "shot 0\n"
                script += "".join(self.press(turn, 0.9, 0.5) + f"shot {i}\n" for i in range(1, self.PAGES))
                script += self.press(turn, 0.1, 0.5) * 2  # now on page 2
                for name, step in forward.items():
                    script += f"{step}shot {name.replace(' ', '_')}\n" + self.press(turn, 0.1, 0.5)
                for name, step in back.items():
                    script += f"{step}shot {name.replace(' ', '_')}\n" + self.press(turn, 0.9, 0.5)
                script += self.press(turn, 0.5, 0.5) + "shot sheet\n" + self.press(turn, 0.5, 0.05) + "shot closed\n"
                script += self.slide(turn, (0.5, 0.002), (0.5, 0.5)) + "shot light\n"
                run = self.read(script, text)
                pages = [run.shot(str(i)) for i in range(self.PAGES)]
                self.assertEqual(len({tuple(map(bytes, page)) for page in pages}), self.PAGES)
                for name in forward:
                    self.assertSameShot(run.shot(name.replace(" ", "_")), pages[3])
                for name in back:
                    self.assertSameShot(run.shot(name.replace(" ", "_")), pages[1])
                self.assertSameShot(run.shot("closed"), pages[2])
                for name in ("sheet", "light"):
                    self.assertNotIn(run.shot(name), pages)

    def test_the_edges_set_the_light(self):
        self.settings(frontlightBrightness=30, frontlightWarmth=50, frontlightOn=1)
        up = lambda x: self.slide(0, (x, 0.7), (x, 0.3), 600)
        run = self.read(f"shot page\n{up(0.01)}shot left\n{up(0.99)}shot right\n", prose(20))
        level = lambda e: (e["cool"], e["warm"])
        left, right = run.between("page", "left", "light"), run.between("left", "right", "light")
        self.assertGreater(sum(level(left[-1])), sum(level(left[0])))
        self.assertGreater(right[-1]["warm"], right[0]["warm"])
        self.assertLess(right[-1]["cool"], right[0]["cool"])
        self.assertSameShot(run.shot("page"), run.shot("right"))

    def test_the_home_key(self):
        script = f"text page\nshot page\nhome\n{PAUSE}{PAUSE}text night\nshot night\nhome_hold\n{PAUSE}text home\n"
        run = self.read(script, prose(20))
        self.assertTrue(run.between("page", "night", "light"))
        self.assertEqual(self.said(run, "page"), self.said(run, "night"))
        self.assertIn("Magazine", self.said(run, "home"))


class Sheet(Reader):
    """The sheet over the page: the time that is left, then words. A book with chapters also has a way through them."""

    def open(self, *chapters):
        return self.read(f"text page\n{TOOLBAR}text sheet\n{tap(380, 730)}text more\n", *chapters)

    def on_top(self, run, name):
        """The words of the sheet. The page under it is in the list too."""
        below = len(run.text("page"))
        return " ".join(word["text"] for word in run.text(name)[below:])

    def test_a_piece_without_chapters(self):
        run = self.open(prose(20))
        # 6,829 bytes with the chapter's markup: 951 words at 230 a minute is 4.1 minutes, rounded up to 5.
        self.assertEqual(self.on_top(run, "sheet"), "5 minutes left Contents Text More")

    def test_a_book_with_chapters(self):
        run = self.open(prose(20), prose(20), prose(20))
        sheet = self.on_top(run, "sheet")
        self.assertIn("Chapter 1", sheet)
        self.assertNotIn("%", sheet)
        self.assertTrue(sheet.endswith("Contents Text More"), sheet)

    def test_more_holds_three_things(self):
        more = self.on_top(self.open(prose(20)), "more")
        for name in ("Passages", "Drop", "Show page as QR"):
            self.assertIn(name, more)
        for gone in ("Sync", "Auto", "Bookmark", "%"):
            self.assertNotIn(gone, more)

    def test_drop_goes_home_at_once(self):
        run = self.read(f"{TOOLBAR}{tap(380, 730)}{tap(100, 584)}text after\n", prose(20))
        after = self.said(run, "after").replace(" ", "")
        self.assertIn("NEXT", after)
        self.assertNotIn("CONTINUE", after)


class TimeLeft(Reader):
    def test_it_is_the_same_the_first_time_and_after_a_restart(self):
        first = self.said(self.read("text page\n", prose(40)), "page")
        run = self.run_script(f"{PAUSE}{tap(240, 200)}wait 1000\ntext page\n", "--continue")
        self.assertEqual(self.said(run, "page"), first)
        self.assertIn("9 minutes left", first)  # 13,429 bytes with the markup: 1,871 words, 8.1 minutes, rounded up


class FirstPage(Reader):
    def test_a_book_opens_on_its_text(self):
        """A cover and a title page come before the text, and the book does not say where that starts."""
        text = "<h2>I</h2><p>It began.</p>" + prose(20)
        run = self.read("text page\n", "<h1>A</h1>", "<p>Printed by nobody.</p>", text)
        self.assertIn("It began.", self.said(run, "page"))

    def test_an_article_opens_on_its_opener(self):
        article(self.card / "Books" / "A.epub", prose(20), [])
        run = self.run_script(OPEN_FIRST_BOOK + "text page\n")
        self.assertIn("A lamp", self.said(run, "page"))


if __name__ == "__main__":
    unittest.main()
