"""T4: each screen, with gray letters and without, measured against the pixels in docs/lamplight/spec.md."""

import math
import os
import shutil
import subprocess
import sys

from lampsim import EVENING, NEXT_PAGE, REPOSITORY, Magazine, book, known, png, prose, waits_for
from measure import (
    BUTTON,
    BUTTON_SMALL,
    HEADING,
    HEADING_FINISH,
    LABEL,
    LEFT,
    META,
    NUMERAL_ISSUE,
    NUMERAL_LEAD,
    NUMERAL_TIME,
    RIGHT,
    ROLES,
    STANDFIRST,
    TITLE_CONTENTS,
    TITLE_HOME,
    TITLE_LEAD,
    TITLE_ROW,
    ScreenCase,
    both_letters,
    font_id,
    foot,
    width,
    BOLD,
    ITALIC,
)

HOME = "idle\nwait 500\n"
LOOK = "idle\nwait 500\nshot {0}\ntext {0}\n".format
ISSUES = HOME + "tap 100 740\nidle\nwait 500\n"
CONTENTS = ISSUES + "tap 240 130\nidle\nwait 500\n"
FIRST_PIECE = CONTENTS + "tap 240 180\nidle\nwait 2000\n"
FIRST_PAGE = FIRST_PIECE + NEXT_PAGE
SHEET = "drag 240 2 240 300 200\nidle\nwait 800\n"
CAP = 0.64  # the height of a capital, for the size of the type


def cap(kind):
    return kind[1] * 150 / 72 * CAP


class Home(ScreenCase):
    def setUp(self):
        super().setUp()
        self.magazine = Magazine(self.card)
        book(self.card / "Books/The long road.epub", "The long road", ["<h1>One</h1>" + prose(20)] * 3, author="A. Pen")

    @both_letters
    def test_frame_and_cells(self):
        run = self.look(HOME + LOOK("home"))
        glass = run.shot("home")
        self.assertText(run, "home", "Tuesday 9 June", 36, META, left=18)
        self.assertText(run, "home", "Settings", 36, META, right=462)
        self.assertFrame(glass, 16, 52, 448, 732)
        self.assertAcross(glass, 354, 36, 444)
        self.assertAcross(glass, 402, 16, 464)
        self.assertAcross(glass, 440, 16, 464)
        self.assertAcross(glass, 696, 16, 464)
        self.assertDown(glass, 98, 440, 696)
        self.assertNode(glass, 98, 440, 3)
        self.assertNode(glass, 98, 696, 3)
        for y in (524, 608):  # one dot in three, only between rows
            self.assertTrue(
                all(sum(glass[y][x : x + 3].count(0) for x in range(a, a + 1)) == 1 for a in range(118, 440, 3))
            )
        for column in (1, 2):
            self.assertDown(glass, 16 + round(448 * column / 3), 696, 784)
        # Nothing outside the frame but the line above it.
        for x, y, w, h in ((0, 0, 16, 800), (464, 0, 16, 800), (0, 44, 480, 7), (0, 788, 480, 12)):
            self.assertBlank(glass, x, y, w, h)

    @both_letters
    def test_the_first_cell(self):
        run = self.look(HOME + LOOK("home"))
        self.assertText(run, "home", "READ IT NOW", 84, LABEL, center=240)
        self.assertText(run, "home", "The price", 136, TITLE_HOME, center=240)
        self.assertText(run, "home", "of a bridge", 184, TITLE_HOME, center=240)
        self.assertText(run, "home", "Why a town paid for the same", 224, STANDFIRST, center=240)
        self.assertText(run, "home", "stones three times.", 254, STANDFIRST, center=240)
        self.assertInk(run.shot("home"), 240 - 40, 300 - 37, 80, 74, center=(240, 300), near=6)
        self.assertText(run, "home", "Works in Progress", 383, META, left=36)
        self.assertText(run, "home", "4 min", 383, META, right=444)  # minutes are rounded up

    @both_letters
    def test_next(self):
        run = self.look(HOME + LOOK("home"))
        self.assertText(run, "home", "NEXT", 431, LABEL, left=116)
        rows = [440 + 84 * i for i in range(3)]
        for piece in run.pieces("home"):
            if piece["text"] == "min":  # the unit stands on the second line of the row
                self.assertEqual(piece["x"], 37)
        times = [p for p in run.pieces("home") if p["style"] == 2 and p["text"].isdigit()]
        self.assertEqual(len(times), 3)
        for top, time in zip(rows, times):
            self.assertText(run, "home", time["text"], time["baseline"], NUMERAL_TIME, center=57)
            lines = [p for p in run.pieces("home") if p["x"] == 116 and top < p["baseline"] < top + 84]
            self.assertEqual(time["baseline"], lines[0]["baseline"], "time and title stand on one line")
            self.assertEqual(len(lines), 2, "two lines of title, or one and the byline")
            middle = (lines[0]["baseline"] - cap(TITLE_ROW) + lines[1]["baseline"]) / 2
            self.assertAlmostEqual(middle, top + 42, delta=2, msg="the block stands in the middle of its row")
            self.assertBlank(run.shot("home"), 457, top + 2, 6, 80)

    @both_letters
    def test_the_sources(self):
        run = self.look(HOME + LOOK("home"))
        for center, name, count in ((90, "Magazine", "7 new"), (240, "Books", "1 new"), (389, "Lessons", "0 here")):
            self.assertText(run, "home", name, 735, (1, 16, 0), center=center)
            self.assertText(run, "home", count, 763, META, center=center)

    def test_a_title_of_three_lines(self):
        """Then there is no room for the ornament."""
        rows = self.magazine.pieces["26"]
        rows[0]["title"] = "What the harbor knew about the men in the tower"
        self.magazine.write("26", {"version": 2, "key": "26", "pieces": rows})
        run = self.run_script(HOME + LOOK("home"))
        title = [p for p in run.pieces("home") if p["font"] == font_id(*TITLE_HOME[:2])]
        self.assertEqual([p["baseline"] for p in title], [136, 184, 232])
        self.assertBlank(run.shot("home"), 200, 312, 80, 40)

    @both_letters
    def test_an_empty_card(self):
        for folder in (self.magazine.folder, self.card / "Books"):
            shutil.rmtree(folder, ignore_errors=True)
        run = self.look(HOME + LOOK("home"))
        self.assertIn("Nothing here yet.", run.said("home"))
        self.assertIn("Add an EPUB to the Books folder.", run.said("home"))
        self.assertInk(run.shot("home"), 160, 60, 160, 330)


class Issues(ScreenCase):
    def setUp(self):
        super().setUp()
        self.magazine = Magazine(self.card)

    @both_letters
    def test_the_newest(self):
        run = self.look(ISSUES + LOOK("issues"))
        glass = run.shot("issues")
        self.assertText(run, "issues", "WORKS IN PROGRESS", 42, LABEL, center=240)
        self.assertDoubleRule(glass, 58)
        self.assertDown(glass, 148, 64, 200)
        self.assertAcross(glass, 200, LEFT, RIGHT)
        self.assertText(run, "issues", "26", 156, NUMERAL_LEAD, center=88)
        self.assertText(run, "issues", "THE NEWEST", 100, LABEL, left=166)
        self.assertText(run, "issues", "The price", 136, TITLE_LEAD, left=166)
        self.assertText(run, "issues", "of a bridge", 172, TITLE_LEAD, left=166)
        self.assertColumn(glass)

    @both_letters
    def test_the_others(self):
        run = self.look(ISSUES + LOOK("issues"))
        for i in range(25):
            number = 25 - i
            row, column = divmod(i, 5)
            x = LEFT + 84.8 * (column + 0.5)
            self.assertText(run, "issues", str(number), 200 + 100 * row + 54, NUMERAL_ISSUE, center=x)
        years = {p["text"]: p for p in run.pieces("issues") if p["text"].startswith("20") and len(p["text"]) == 4}
        # Below the newest issue of each year, and 2026 has only the one at the top.
        self.assertEqual(sorted(years), ["2020", "2021", "2022", "2023", "2024", "2025"])
        for year, number in (("2025", 22), ("2024", 18), ("2020", 2)):
            row, column = divmod(25 - number, 5)
            self.assertText(run, "issues", year, 200 + 100 * row + 84, META, center=LEFT + 84.8 * (column + 0.5))

    @both_letters
    def test_the_cells_at_the_bottom(self):
        run = self.look(ISSUES + LOOK("issues"))
        glass = run.shot("issues")
        self.assertAcross(glass, 700, LEFT, RIGHT)
        self.assertAcross(glass, 757, LEFT, RIGHT)
        for i, name in enumerate(("Special", "Notes", "Topics")):
            self.assertText(run, "issues", name, 738, (1, 16, 0), center=LEFT + 424 * (i + 0.5) / 3)
            if i:
                self.assertDown(glass, LEFT + round(424 * i / 3), 700, 758)

    @both_letters
    def test_an_issue_being_read_has_a_diamond(self):
        read = (
            ISSUES + "tap 70 250\nidle\nwait 500\ntap 240 180\nidle\nwait 1500\n" + NEXT_PAGE + "home_hold\n" + ISSUES
        )
        run = self.look(read + LOOK("issues"))
        self.assertInk(run.shot("issues"), 60, 268, 22, 16, center=(LEFT + 42.4, 276))
        self.assertBlank(run.shot("issues"), 145, 268, 22, 16)


class Contents(ScreenCase):
    def setUp(self):
        super().setUp()
        self.magazine = Magazine(self.card)

    @both_letters
    def test_rows(self):
        run = self.look(CONTENTS + LOOK("contents"))
        glass = run.shot("contents")
        self.assertText(run, "contents", "WORKS IN PROGRESS", 42, LABEL, center=240)
        self.assertDoubleRule(glass, 58)
        self.assertText(run, "contents", "Issue 26", 102, HEADING, center=240)
        self.assertAcross(glass, 122, LEFT, RIGHT)
        self.assertAcross(glass, 722, LEFT, RIGHT)
        self.assertDown(glass, 98, 122, 722)
        self.assertText(run, "contents", "1 of 2", 764, META, center=240)
        self.assertText(run, "contents", "The price of a bridge", 177, TITLE_CONTENTS, left=116)
        self.assertColumn(glass)
        for i in range(5):
            top = 122 + 120 * i
            self.assertNode(glass, 445, top + 60, 5)
            lines = [p for p in run.pieces("contents") if p["x"] == 116 and top < p["baseline"] < top + 120]
            times = [p for p in run.pieces("contents") if p["x"] < 98 and top < p["baseline"] < top + 120]
            self.assertEqual(times[0]["baseline"], lines[0]["baseline"])
            self.assertText(run, "contents", times[0]["text"], times[0]["baseline"], NUMERAL_TIME, center=63)
            middle = (lines[0]["baseline"] - cap(TITLE_CONTENTS) + lines[-1]["baseline"]) / 2
            self.assertAlmostEqual(middle, top + 60, delta=2, msg="the block stands in the middle of its row")
            self.assertBlank(glass, 435, top + 2, 4, 116)

    @both_letters
    def test_topics(self):
        run = self.look(ISSUES + "tap 400 730\n" + LOOK("topics") + "tap 240 150\n" + LOOK("topic"))
        glass = run.shot("topics")
        self.assertText(run, "topics", "WORKS IN PROGRESS", 42, LABEL, center=240)
        self.assertDoubleRule(glass, 58)
        self.assertText(run, "topics", "Topics", 102, HEADING, center=240)
        self.assertColumn(glass)
        for name in ("Cities", "History", "Science", "Technology", "Trade"):
            self.assertIn(name, run.said("topics"))
        self.assertText(run, "topic", "Cities", 102, HEADING, center=240)
        self.assertColumn(run.shot("topic"))


class Opener(ScreenCase):
    """The first page of what press makes. The lesson in its examples has a title, a standfirst and a length."""

    def setUp(self):
        super().setUp()
        press = [sys.executable, "-m", "press", "lesson", "press/examples/why-ice-floats.md", "--card", self.card]
        where = {**os.environ, "PYTHONDONTWRITEBYTECODE": "1"}
        done = subprocess.run(press, cwd=REPOSITORY / "tools", env=where, capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stderr)

    @both_letters
    def test_title_and_standfirst(self):
        run = self.look(HOME + "tap 240 150\nidle\nwait 1500\n" + LOOK("opener"))
        self.assertIn("WHYICEFLOATS", "".join(run.said("opener").split()))
        self.assertIn("A pond freezes from the top, and that keeps the fish alive.", run.said("opener"))
        self.assertColumn(run.shot("opener"))
        self.assertBlank(run.shot("opener"), 0, 765, 480, 35)

    @waits_for("opener")
    @both_letters
    def test_frame(self):
        run = self.look(HOME + "tap 240 150\nidle\nwait 1500\n" + LOOK("opener"))
        glass = run.shot("opener")
        self.assertDoubleRule(glass, 44)
        label = next(word for word in run.text("opener") if word["text"].startswith("LESSON"))
        self.assertAlmostEqual(label["baseline"], 82, delta=1)
        self.assertAcross(glass, 100, 196, 285)
        # The lower block ends on the last baseline a page can have, 708 (docs/lamplight/decisions.md).
        self.assertAcross(glass, 657, LEFT, RIGHT)
        self.assertInk(glass, 28, 668, 424, 26)
        self.assertInk(glass, 170, 426, 140, 140, center=(240, 496), near=8)
        self.assertTrue(any(all(v < 128 for v in glass[y][40:440]) for y in (708, 709, 710)))


def article(card, body, **more):
    """One article of its own, the first cell of Home."""
    book(card / "Books/The article.epub", "The article", [body], **more)


READ = "idle\nwait 500\ntap 240 150\nidle\nwait 2000\n"
GRID = range(62, 709, 34)


class ReaderPage(ScreenCase):
    def setUp(self):
        super().setUp()
        self.magazine = Magazine(self.card)

    @both_letters
    def test_page_and_folio(self):
        run = self.look(FIRST_PAGE + LOOK("page"))
        glass = run.shot("page")
        lines = sorted({w["baseline"] for w in run.text("page")})
        self.assertEqual(lines, [*GRID, 780])
        self.assertColumn(glass)
        self.assertBlank(glass, 0, 0, 480, 34)
        self.assertText(run, "page", "4 minutes left", 780, META, center=240)
        # The part that is read is 3 px thick, and starts at the left.
        read = [x for x in range(LEFT, RIGHT) if all(glass[y][x] < 128 for y in (747, 748, 749))]
        self.assertGreater(len(read), 10)
        # Then the star, with a little air on both sides, and a thin rule to the right edge.
        star = self.star(glass)
        self.assertEqual([x for x in read if x < star - 7], list(range(LEFT, star - 10)))
        self.assertLess(max(read), star + 5)
        for x in (*range(star - 10, star - 7), *range(star + 8, star + 11)):
            self.assertGreater(glass[748][x], 127)
        self.assertAcross(glass, 748, star + 11, RIGHT)

    @both_letters
    def test_the_foot_of_each_line(self):
        run = self.look(FIRST_PAGE + LOOK("page"))
        for baseline in GRID:
            self.assertAlmostEqual(foot(run.shot("page"), LEFT, RIGHT, baseline), baseline, delta=1)

    @both_letters
    def test_night_has_the_same_lines_and_more_ink(self):
        run = self.look(FIRST_PAGE + LOOK("day") + "home\n" + LOOK("night"))
        place = [(w["x"], w["baseline"], w["text"]) for w in run.text("day")]
        self.assertEqual([(w["x"], w["baseline"], w["text"]) for w in run.text("night")], place)
        self.assertGreater(run.shot("night").black(), run.shot("day").black() * 1.1)
        self.assertColumn(run.shot("night"))

    def star(self, glass):
        """Where the star at the end of what is read stands on the rule."""
        (x,) = [x for x in range(LEFT, RIGHT + 8) if all(glass[y][x] < 128 for y in range(741, 756))]
        return x

    def test_nodes(self):
        """A diamond for each section, and none if there are more than 12."""
        for count in (4, 13):
            with self.subTest(sections=count):
                chapters = [f"<h2>Part {i + 1}</h2>{prose(3, start=i)}" for i in range(count)]
                book(self.card / "Books/Parts.epub", "Parts", chapters)
                run = self.run_script(
                    HOME + "tap 240 740\nidle\nwait 500\ntap 240 180\nidle\nwait 2500\n" + LOOK("page")
                )
                glass = run.shot("page")
                nodes = [x for x in range(LEFT + 4, RIGHT - 4) if glass[751][x] < 128 and glass[745][x] < 128]
                nodes = [x for x in nodes if abs(x - self.star(glass)) > 10]
                self.assertEqual(len(nodes), count - 1 if count <= 12 else 0)

    @waits_for("passage marks")
    @both_letters
    def test_passage(self):
        """By day a bar beside the lines and dots behind the words, at night only the bar."""
        keep = self.keep_words(FIRST_PAGE, (60, 315), (300, 350))
        run = self.look(FIRST_PAGE + keep + LOOK("day") + "home\n" + LOOK("night"))
        for shot in ("day", "night"):
            bar = [y for y in range(800) if all(run.shot(shot)[y][x] < 128 for x in (14, 15, 16))]
            self.assertGreaterEqual(len(bar), 34 * 2 - 8, f"the bar at x 14 by {shot}")
            self.assertBlank(run.shot(shot), 0, 0, 14, 800)
            self.assertBlank(run.shot(shot), 17, 0, 3, 800)
        self.assertGreater(self.dots(run.shot("day")), 100)
        self.assertEqual(self.dots(run.shot("night")), 0)

    @staticmethod
    def dots(glass):
        """Single black pixels, 4 px apart on every third row."""
        return sum(
            glass[y][x] < 128
            and not any(glass[y + a][x + b] < 128 for a, b in ((0, 1), (0, -1), (1, 0), (-1, 0)))
            and (glass[y][x + 4] < 128 or glass[y][x - 4] < 128)
            for y in range(40, 720)
            for x in range(28, 448)
        )


class Heading(ScreenCase):
    """A 96 px hair rule 28 px above the baseline, the heading as a label, a free line before it and none after."""

    @waits_for("headings")
    @both_letters
    def test_heading(self):
        article(self.card, prose(2) + "<h2>The second part</h2>" + prose(6))
        # A page holds 20 lines, so the heading is on the second one.
        run = self.look(READ + NEXT_PAGE + LOOK("page"))
        words = run.text("page")
        at = next(i for i, word in enumerate(words) if word["text"] == "THE" and words[i + 1]["text"] == "SECOND")
        heading = words[at : at + 3]
        self.assertEqual([word["text"] for word in heading], ["THE", "SECOND", "PART"])
        baseline = heading[0]["baseline"]
        self.assertEqual({word["baseline"] for word in heading}, {baseline})
        # Reader text has the reader's fonts, so the size is checked by where the words stand:
        # a bold label of 10 points, 2 px between capitals and 160 percent of a space between words.
        x = LEFT
        for word in heading:
            self.assertEqual(word["style"] & 3, BOLD, word["text"])
            self.assertAlmostEqual(word["x"], x, delta=2, msg=word["text"])
            x += width(LABEL, word["text"]) + 2 * len(word["text"]) + 1.6 * width(LABEL, " ")
        end = round(heading[-1]["x"] + width(LABEL, "PART") + 8)
        on_glass = foot(run.shot("page"), LEFT, end, baseline, heading[0]["black"])
        self.assertAlmostEqual(on_glass, baseline, delta=1, msg="the foot of the heading on the glass")
        self.assertAcross(run.shot("page"), baseline - 28, LEFT, LEFT + 96)
        lines = sorted({w["baseline"] for w in words if w["baseline"] < 740})
        here = lines.index(baseline)
        self.assertEqual((lines[here] - lines[here - 1], lines[here + 1] - lines[here]), (68, 34))
        self.assertIn(baseline, GRID)


class Note(ScreenCase):
    """A dagger in the text, and the note at the foot of the page below a 96 px rule."""

    @waits_for("notes")
    @both_letters
    def test_note(self):
        body = prose(1) + '<p>The lamp was lit.<a epub:type="noteref" href="#n1">1</a> Nobody saw it.</p>' + prose(1)
        body += '<aside epub:type="footnote" id="n1"><p>By the keeper, as the log says.</p></aside>'
        article(self.card, body)
        run = self.look(READ + LOOK("page"))
        self.assertIn("\u2020", run.said("page"))
        note = [w for w in run.text("page") if w["text"] in ("keeper,", "log", "says.")]
        self.assertEqual({w["baseline"] for w in note}, {708})
        rule = [y for y in range(640, 700) if run.shot("page").runs(y, LEFT, 200)[:1] == [(LEFT, LEFT + 96)]]
        self.assertEqual(len(rule), 1)


class Chart(ScreenCase):
    """A drawing of 424 px is shown dot for dot, between a title and a caption, in a frame."""

    def setUp(self):
        super().setUp()
        self.drawing = lambda x, y: 0 if (x // 8 + y // 8) % 2 else 255
        figure = '<figure><img src="chart.png" alt="A chart"/><figcaption>Lamps lit in each year.</figcaption></figure>'
        article(self.card, prose(1) + figure + prose(1), files={"chart.png": png(424, 320, self.drawing)})

    @both_letters
    def test_dot_for_dot(self):
        run = self.look(READ + LOOK("page") + NEXT_PAGE + LOOK("second"))
        for shot in ("page", "second"):
            glass = run.shot(shot)
            tops = [y for y in range(400) if all(row.count(0) > 200 for row in glass[y : y + 8])]
            if tops:
                break
        self.assertTrue(tops, "the drawing is on neither page")
        top = tops[0]
        wrong = sum(
            (glass[top + y][LEFT + x] < 128) != (self.drawing(x, y) == 0) for y in range(320) for x in range(424)
        )
        self.assertEqual(wrong, 0)


class LightSheet(ScreenCase):
    def setUp(self):
        super().setUp()
        self.magazine = Magazine(self.card)

    @both_letters
    def test_over_a_page(self):
        run = self.look(FIRST_PAGE + LOOK("page") + SHEET + LOOK("sheet"))
        glass, page = run.shot("sheet"), run.shot("page")
        # The page below stays. Gray pixels at the edges of its letters may become black or white.
        changed = [y for y in range(411, 800) for a, b in zip(glass[y], page[y]) if a != b and b in (0, 255)]
        self.assertEqual(changed, [])
        self.assertAcross(glass, 408, 0, 480, 2)
        self.assertText(run, "sheet", "Night", 73, BUTTON, left=112)
        self.assertText(run, "sheet", "the lowest light you can read by", 102, META, left=112)
        self.assertGreater(sum(row[28:452].count(0) for row in glass[34:118]), 424 * 84 * 0.85, "a black bar")
        self.assertInk(glass, 214, 392, 52, 4, center=(240, 394))
        for name, label, track in (("LIGHT", 160, 194), ("WARMTH", 238, 272)):
            self.assertText(run, "sheet", name, label, LABEL, left=LEFT)
            self.assertTrue(self.dark(glass[track], 300, RIGHT), f"no track at y {track}")

            ticks = [x for x in range(LEFT, RIGHT) if glass[track - 5][x] < 128]
            self.assertGreaterEqual(len(ticks), 10)
        self.assertFrame(glass, 28, 302, 424, 64)
        self.assertDown(glass, 240, 302, 366)
        self.assertText(run, "sheet", "White on black", 342, BUTTON_SMALL, center=134)
        self.assertText(run, "sheet", "Clean the page", 342, BUTTON_SMALL, center=346)

    @both_letters
    def test_value_of_the_light(self):
        run = self.look(FIRST_PAGE + SHEET + LOOK("off") + "tap 240 194\n" + LOOK("half"))
        self.assertIn("off", run.said("off"))
        self.assertIn("12", run.said("half"))
        self.assertText(run, "half", "12", 160, META, right=RIGHT)
        self.assertNode(run.shot("half"), 240, 194, 9)

    @known("Q02")
    def test_the_words_stay_in_the_column(self):
        run = self.run_script(FIRST_PAGE + SHEET + LOOK("sheet"))
        for y in (140, 220):  # the lines of the labels; the knobs of the tracks may stand out
            self.assertBlank(run.shot("sheet"), 0, y, LEFT, 30)
            self.assertBlank(run.shot("sheet"), RIGHT + 2, y, 480 - RIGHT - 2, 30)

    def test_the_value_ends_at_the_edge(self):
        """It is placed by the end of its ink. An italic f reaches past the place of the next letter."""
        run = self.run_script(FIRST_PAGE + SHEET + LOOK("off") + "tap 240 194\n" + LOOK("on"))
        for shot in ("off", "on"):
            box = run.shot(shot).box(300, 136, 480, 170)
            self.assertIn(box[2], (RIGHT - 1, RIGHT), f"the value of the light, {shot}")

    @both_letters
    def test_at_night(self):
        run = self.look(FIRST_PAGE + "home\nidle\nwait 1500\n" + SHEET + LOOK("sheet"))
        glass = run.shot("sheet")
        self.assertLess(sum(row[28:452].count(0) for row in glass[34:118]), 424 * 84 * 0.3, "a white bar")
        self.assertAcross(glass, 34, 28, 452, 2)
        self.assertText(run, "sheet", "Night", 73, BUTTON, left=112)


class TextPanel(ScreenCase):
    """The values of the reader's Text panel stand against the right edge of the column."""

    def setUp(self):
        super().setUp()
        self.magazine = Magazine(self.card)

    def test_the_values_end_at_the_edge(self):
        toolbar = FIRST_PAGE + "tap 240 400\nidle\nwait 800\n"
        run = self.run_script(toolbar + self.press(toolbar, "Text") + LOOK("panel"))
        glass = run.shot("panel")
        values = [p for p in run.pieces("panel") if p["style"] & 3 == ITALIC and p["x"] > 300 and p["baseline"] > 420]
        self.assertIn("Off", [piece["text"] for piece in values], run.said("panel")[-300:])
        for piece in values:
            box = glass.box(piece["x"] - 8, piece["baseline"] - 24, 480, piece["baseline"] + 9)
            self.assertIn(box[2], (RIGHT - 1, RIGHT), f"where {piece['text']!r} ends")


class LowestLight(ScreenCase):
    """It comes by itself on the first evening that Night is used."""

    def setUp(self):
        super().setUp()
        self.magazine = Magazine(self.card)

    @both_letters
    def test_screen(self):
        run = self.look(HOME + "home\nidle\nwait 1000\n" + LOOK("lowest"), clock=EVENING + 3600)
        glass = run.shot("lowest")
        self.assertText(run, "lowest", "Your lowest light", 86, TITLE_HOME, center=240)
        self.assertAcross(glass, 112, 192, 288)
        self.assertEqual(min(w["baseline"] for w in run.text("lowest") if w["baseline"] > 112), 164)
        self.assertFrame(glass, 28, 508, 424, 46)
        for i in range(1, 8):
            self.assertDown(glass, 28 + 53 * i, 508, 554)
        self.assertFrame(glass, 28, 640, 424, 64)
        self.assertText(run, "lowest", "Start", 681, BUTTON, center=134)
        self.assertText(run, "lowest", "Keep this", 681, BUTTON, center=346)
        self.assertText(run, "lowest", "You can change it later in Settings.", 764, META, center=240)
        self.assertRegex(run.said("lowest"), r"Step \d of 8")
        self.assertColumn(glass)

    def test_one_cell_for_each_step(self):
        start = HOME + "home\nidle\nwait 200\ntap 134 672\n"
        script = start + "".join(f"idle\nshot s{i}\ntext s{i}\nwait 2000\n" for i in range(3))
        run = self.run_script(script, clock=EVENING + 3600)
        for i in range(3):
            step = next(int(p["text"].split()[1]) for p in run.pieces(f"s{i}") if p["text"].startswith("Step"))
            glass = run.shot(f"s{i}")
            filled = [k for k in range(8) if all(v < 128 for v in glass[531][28 + 53 * k + 6 : 28 + 53 * k + 47])]
            self.assertEqual(filled, list(range(step)))


class Finish(ScreenCase):
    def setUp(self):
        super().setUp()
        self.magazine = Magazine(self.card)
        article(self.card, prose(1))
        self.start = HOME + "tap 240 740\nidle\nwait 500\ntap 240 180\nidle\nwait 1500\n"

    def assertEnd(self, run):
        """The part that is always there: one piece to read next, a button and Close."""
        glass = run.shot("finish")
        self.assertDoubleRule(glass, 44)
        self.assertAcross(glass, 484, LEFT, RIGHT)
        self.assertText(run, "finish", "NEXT", 513, LABEL, left=LEFT)
        self.assertText(run, "finish", "The price of a bridge", 563, TITLE_LEAD, left=116)
        self.assertInk(glass, 28, 526, 424, 88)
        for row in (glass[635], glass[700]):
            self.assertTrue(self.dark(row, 29, 451), "the button isn't a black bar from 634 to 702")
        self.assertBlank(glass, 28, 704, 424, 20)
        self.assertText(run, "finish", "Read it now", 678, BUTTON, center=240)
        self.assertText(run, "finish", "Close", 756, BUTTON, center=240)
        self.assertColumn(glass)

    def assertTitle(self, run, baseline):
        """The spec names no type for it, only its place."""
        title = next(piece for piece in run.pieces("finish") if piece["text"] == "The article")
        wide = width((*ROLES[title["font"]], title["style"] & 3), "The article")
        self.assertAlmostEqual(title["baseline"], baseline, delta=1)
        self.assertAlmostEqual(title["x"] + wide / 2, 240, delta=3)

    @waits_for("finish")
    @both_letters
    def test_without_passages(self):
        """That part is gone without a word, and the rest stands in the middle of the space."""
        run = self.look(self.start + NEXT_PAGE + LOOK("finish"))
        self.assertEnd(run)
        self.assertNotIn("KEPT", run.said("finish").upper())
        self.assertBlank(run.shot("finish"), 28, 400, 424, 80)
        heading = next(piece for piece in run.pieces("finish") if piece["text"] == "Finis")
        shift = heading["baseline"] - 114
        self.assertText(run, "finish", "Finis", 114 + shift, HEADING_FINISH, center=240)
        self.assertTitle(run, 148 + shift)
        self.assertInk(run.shot("finish"), 192, 160 + shift, 96, 80, center=(240, 192 + shift), near=8)
        # From the top of the F to the foot of the ornament's square, between the two rules.
        top, bottom = heading["baseline"] - cap(HEADING_FINISH), 192 + 48 + shift
        self.assertAlmostEqual((top + bottom) / 2, (50 + 484) / 2, delta=4)

    @waits_for("finish")
    @both_letters
    def test_with_passages(self):
        run = self.look(self.start + self.keep_words(self.start, (60, 145), (300, 180)) + NEXT_PAGE + LOOK("finish"))
        self.assertEnd(run)
        glass = run.shot("finish")
        self.assertText(run, "finish", "Finis", 114, HEADING_FINISH, center=240)
        self.assertTitle(run, 148)
        self.assertInk(glass, 192, 156, 96, 72, center=(240, 192), near=8)
        self.assertAcross(glass, 232, LEFT, RIGHT)
        self.assertText(run, "finish", "YOU KEPT", 264, LABEL, left=LEFT)
        self.assertIn(304, {w["baseline"] for w in run.text("finish")})


class Sleep(ScreenCase):
    """The cover: a double frame with diamonds at its corners, and in it the night: the title, a lamp and the author."""

    def setUp(self):
        super().setUp()
        self.magazine = Magazine(self.card)

    @waits_for("sleep cover")
    @both_letters
    def test_cover(self):
        run = self.look(FIRST_PAGE + "sleep\nshot cover\ntext cover\n")
        glass = run.shot("cover")
        # Strong and hair, as every double rule. The spec has only the places.
        self.assertFrame(glass, 30, 30, 420, 740, thickness=2)
        self.assertFrame(glass, 37, 37, 406, 726)
        for x in (34, 445):  # the joints, wherever they stand on the corners of the two frames
            for y in (34, 765):
                box = self.assertInk(glass, x - 9, y - 9, 18, 18)
                self.assertGreater(sum(row[box[0] : box[2]].count(0) for row in glass[box[1] : box[3]]), 100)
        self.assertText(run, "cover", "WORKS IN PROGRESS", 74, LABEL, center=240)
        self.assertText(run, "cover", "Ada Quill", 700, (0, 15, 2), center=240)
        def dark(points):
            points = list(points)
            return sum(glass[y][x] < 128 for x, y in points) / len(points)

        around = [(x, y, math.hypot(x - 240, y - 499)) for x in range(40, 440) for y in range(40, 760)]
        self.assertGreater(dark((x, y) for x, y, far in around if far > 145 and y > 640), 0.95)
        self.assertTrue(0.6 < dark((x, y) for x, y, _ in around if 150 <= y < 340) < 0.95, "a white title")
        # The lamp is drawn with black lines, and its light ends in grains.
        self.assertTrue(0.08 < dark((x, y) for x, y, far in around if far < 50) < 0.35)
        # It is centred on the flame, so it is the same above and at both sides, and weaker with the distance.
        for side in (lambda x, y: y < 440, lambda x, y: x < 180, lambda x, y: x > 315):
            near, away = (
                dark((x, y) for x, y, far in around if low < far < low + 15 and side(x, y)) for low in (80, 110)
            )
            self.assertTrue(0.1 < near < 0.5 < away < 0.95, (near, away))
        self.assertTrue(all(glass[620][x] < 128 for x in range(200, 281)), "its foot")
        self.assertTrue(all(glass[623][x] > 127 for x in range(200, 281)), "the edge of its foot")
        said = run.said("cover")
        for never in ("minute", "%", "10:"):
            self.assertNotIn(never, said)
        self.assertEqual(run.light()[2:], (0, 0))


class Touch(ScreenCase):
    """Each place to touch works at its upper and at its lower edge, and these are at least 56 px apart."""

    def setUp(self):
        super().setUp()
        self.magazine = Magazine(self.card)

    def check(self, start, places):
        for (x, y, w, h), sign in places:
            with self.subTest(place=(x, y, w, h)):
                self.assertGreaterEqual(h, 56)
                for at in ((x + 3, y + 2), (x + w - 4, y + h - 3)):
                    run = self.run_script(f"{start}tap {at[0]} {at[1]}\nidle\nwait 1200\n" + LOOK("after"))
                    self.assertIn(sign, run.said("after"), f"after a tap at {at}")

    def test_home(self):
        places = [
            ((344, 0, 136, 56), "Card and connections"),
            ((17, 53, 446, 348), "The price of a bridge"),
            ((17, 442, 446, 82), "Why towns forgot"),
            ((17, 526, 446, 82), "How to dig a canal"),
            ((17, 610, 446, 82), "Iron gates"),
            ((17, 698, 148, 84), "THE NEWEST"),
            ((166, 698, 148, 84), "BOOKS"),
            ((316, 698, 147, 84), "LESSONS"),
        ]
        self.check(HOME, places)

    def test_issues_and_contents(self):
        grid = [((28 + 85 * (i % 5), 202 + 100 * (i // 5), 84, 96), f"Issue {25 - i}") for i in (0, 4, 12, 24)]
        bottom = [((28 + 142 * i, 701, 140, 56), sign) for i, sign in enumerate(("Special issue", "Notes", "Cities"))]
        self.check(ISSUES, [((28, 64, 424, 134), "Issue 26"), *grid, *bottom])
        self.check(
            CONTENTS, [((28, 124, 424, 116), "The price of a bridge"), ((28, 604, 424, 116), "Why towns forgot")]
        )
        self.check(ISSUES + "tap 400 730\nidle\nwait 500\n", [((28, 124, 424, 62), "Cities")])

    def test_light_sheet(self):
        # The right end of each track, with the light on.
        for y, sign in ((166, "24"), (244, "10")):
            for at in (y + 2, y + 53):
                run = self.run_script(
                    FIRST_PAGE + SHEET + f"tap 240 194\nidle\nwait 500\ntap 450 {at}\n" + LOOK("after")
                )
                self.assertIn(sign, run.said("after"), f"after a tap at y {at}")
        for at in (36, 115):  # the Night bar
            run = self.run_script(FIRST_PAGE + SHEET + f"tap 240 {at}\nidle\nwait 3000\n")
            self.assertTrue(run.lamplight("light")["is_night"], f"after a tap at y {at}")
        for at in (304, 363):
            run = self.run_script(FIRST_PAGE + SHEET + f"tap 40 {at}\nidle\nwait 3000\n")
            self.assertEqual(run.json(".crosspoint/settings.json")["screenInverted"], 1, f"after a tap at y {at}")

    def test_lowest_light(self):
        evening = HOME + "home\nidle\nwait 1000\n"
        for at in (642, 701):
            start = f"tap 100 {at}\nidle\nwait 300\n"
            script = evening + start + "wait 5000\n" + LOOK("risen") + start + LOOK("again")
            run = self.run_script(script, clock=EVENING + 3600)
            self.assertNotIn("Step 1", run.said("risen"))
            self.assertIn("Step 1", run.said("again"))
            script = evening + f"tap 400 {at}\nidle\nwait 3000\n" + LOOK("kept")
            run = self.run_script(script, clock=EVENING + 3600)
            self.assertIn("Settings", run.said("kept"))
            self.assertTrue(run.lamplight("light")["floor_asked"])
