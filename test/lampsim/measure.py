"""The types and pixels of Lamplight's screens from docs/lamplight/spec.md, and how to find them on a screenshot."""

import functools
import json
import pathlib

from PIL import ImageFont

from lampsim import FONTS, ReaderCase

TEXT, DISPLAY = 0, 1
REGULAR, BOLD, ITALIC, BOLD_ITALIC = range(4)
NAMES = ("Regular", "Bold", "Italic", "BoldItalic")

# Face, points and style of each role on Lamplight's own screens.
META = (TEXT, 13, ITALIC)
STANDFIRST = (TEXT, 14, ITALIC)
LABEL = (TEXT, 10, BOLD)
BODY = (TEXT, 15, REGULAR)
TITLE_HOME = (DISPLAY, 24, REGULAR)
TITLE_LEAD = (DISPLAY, 17, REGULAR)
TITLE_CONTENTS = (DISPLAY, 16, REGULAR)
TITLE_ROW = (DISPLAY, 15, REGULAR)
NUMERAL_LEAD = (DISPLAY, 56, REGULAR)
NUMERAL_ISSUE = (DISPLAY, 27, REGULAR)
NUMERAL_TIME = (DISPLAY, 21, ITALIC)
HEADING = (DISPLAY, 18, ITALIC)
HEADING_FINISH = (DISPLAY, 28, ITALIC)
BUTTON = (DISPLAY, 18, REGULAR)
BUTTON_SMALL = (DISPLAY, 15, REGULAR)

LEFT, RIGHT = 28, 452  # the column of text; hanging punctuation can pass it by 7 px
HANG = 7


def font_id(face, points):
    """How the firmware numbers a font of its own screens (LampFonts.cpp)."""
    value = 2166136261
    for byte in (*b"LAMP", face, points):
        value = (value ^ byte) * 16777619 & 0xFFFFFFFF
    return value - (value >> 31 << 32)


ROLES = {font_id(face, points): (face, points) for face in (TEXT, DISPLAY) for points in range(6, 73)}


@functools.lru_cache
def _face(face, style):
    folder = "LamplightDisplay" if face == DISPLAY else "LamplightDay"
    return ImageFont.truetype(str(pathlib.Path(FONTS) / ".fonts" / folder / f"{folder}-{NAMES[style]}.ttf"), 1000)


def width(kind, text):
    """How wide a text is in pixels. Points are at 150 to an inch."""
    face, points, style = kind
    return _face(face, style).getlength(text) * points * 150 / 72 / 1000


def foot(glass, left, right, baseline, black=True):
    """The row on which the letters stand, looked for on the glass around `baseline`."""
    count = [sum((value < 128) == black for value in glass[y][left:right]) for y in range(baseline - 7, baseline + 7)]
    drops = [above - below for above, below in zip(count, count[1:])]
    return baseline - 6 + drops.index(max(drops)) if any(count) else None


class ScreenCase(ReaderCase):
    """Checks of a screenshot against the numbers of the spec. 1 px off is allowed."""

    def assertAcross(self, glass, y, left, right, thickness=1):
        """A rule from `left` until before `right`. Where rules meet, a diamond can stand on it."""
        for top in (y, y - 1, y + 1):
            rows = [self.dark(glass[row], left + 1, right - 1) for row in range(top, top + thickness)]
            if all(rows):
                edges = [(left - 2, "left"), (right + 1, "right")]
                over = [
                    side for x, side in edges if 0 <= x < 480 and glass[top][x] < 128 and not self.joint(glass, x, top)
                ]
                self.assertEqual(over, [], f"the rule at y {top} goes on")
                between = range(left + 8, right - 8, 7)
                for row in (top - 1, top + thickness):
                    thick = sum(glass[row][x] < 128 for x in between)
                    self.assertLess(thick, len(between) / 2, f"the rule at y {top} is thicker than {thickness}")
                return
        self.fail(f"no rule of {thickness} px at y {y} from {left} to {right}: {glass.runs(y)[:6]}")

    @staticmethod
    def dark(row, left, right):
        return all(value < 128 for value in row[left:right])

    @staticmethod
    def joint(glass, x, y):
        return any(glass[row][x] < 128 for row in (max(y - 1, 0), min(y + 1, 799)))

    def assertDown(self, glass, x, top, bottom):
        for at in (x, x - 1, x + 1):
            if all(glass[y][at] < 128 for y in range(top + 1, bottom - 1)):
                return
        self.fail(f"no rule at x {x} from {top} to {bottom}: {glass.column_runs(x)[:6]}")

    def assertFrame(self, glass, x, y, w, h, thickness=1):
        self.assertAcross(glass, y, x, x + w, thickness)
        self.assertAcross(glass, y + h - thickness, x, x + w, thickness)
        self.assertDown(glass, x, y, y + h)
        self.assertDown(glass, x + w - 1, y, y + h)

    def assertDoubleRule(self, glass, y, left=LEFT, right=RIGHT):
        """2 px, a gap of 3 and 1 px."""
        self.assertAcross(glass, y, left, right, 2)
        self.assertAcross(glass, y + 5, left, right)

    def assertNode(self, glass, x, y, radius):
        """A filled diamond, with white at its corners."""
        for dx, dy in ((0, 0), (radius - 1, 0), (1 - radius, 0), (0, radius - 1), (0, 1 - radius)):
            self.assertLess(glass[y + dy][x + dx], 128, f"no diamond at {x}, {y}")
        for dx, dy in ((radius, radius), (-radius, radius), (radius, -radius), (-radius, -radius)):
            self.assertGreaterEqual(glass[y + dy][x + dx], 128, f"a blot, not a diamond, at {x}, {y}")

    def assertInk(self, glass, x, y, w, h, center=None, near=2):
        """Something is drawn in this part, and its middle is at `center`."""
        box = glass.box(x, y, x + w, y + h)
        self.assertIsNotNone(box, f"nothing is drawn in {x}, {y}, {w}, {h}")
        if center:
            middle = (box[0] + box[2]) / 2, (box[1] + box[3]) / 2
            self.assertAlmostEqual(middle[0], center[0], delta=near, msg=f"ink at {box}")
            self.assertAlmostEqual(middle[1], center[1], delta=near, msg=f"ink at {box}")
        return box

    def assertBlank(self, glass, x, y, w, h):
        self.assertIsNone(glass.box(x, y, x + w, y + h), f"ink where nothing belongs: {x}, {y}, {w}, {h}")

    def assertText(self, run, shot, text, baseline, kind, left=None, right=None, center=None):
        """A text stands where the spec wants it: its type and place in the log, and its foot on the glass."""
        found = [piece for piece in run.pieces(shot) if piece["text"] == text]
        self.assertTrue(found, f"{text!r} isn't on the screen: {run.said(shot)[:300]}")
        # Of words that were drawn more than once at a place, the last are the ones to be seen.
        piece = min(reversed(found), key=lambda one: abs(one["baseline"] - baseline))
        self.assertAlmostEqual(piece["baseline"], baseline, delta=1, msg=text)
        self.assertEqual((ROLES.get(piece["font"]), piece["style"] & 3), (kind[:2], kind[2]), f"the type of {text!r}")
        wide = width(kind, text)
        if kind == LABEL:
            wide += 1.6 * (len(text) - 1)
        x = left if left is not None else right - wide if right is not None else center - wide / 2
        # Advances are rounded in the firmware, so a long line can be a little wider or narrower.
        self.assertAlmostEqual(piece["x"], x, delta=2 + wide / 100, msg=f"where {text!r} starts")
        if text[0].isdigit() and set(text.split()[0]) & set("34579"):
            return  # old-style figures that hang below the line
        on_glass = foot(run.shot(shot), piece["x"], round(piece["x"] + wide), piece["baseline"], piece["black"])
        self.assertAlmostEqual(on_glass, baseline, delta=1, msg=f"the foot of {text!r} on the glass")

    def assertColumn(self, glass, left=LEFT, right=RIGHT, top=0, bottom=800):
        """No ink beside the column. Punctuation can hang out by 7 px."""
        for x, w in ((0, left - HANG), (right + HANG, 480 - right - HANG)):
            self.assertBlank(glass, x, top, w, bottom - top)

    def assertOnlyBlackAndWhite(self, run):
        for shot in run.out.glob("*.png"):
            self.assertLessEqual(run.shot(shot.stem).tones(), {0, 255}, shot.stem)

    gray = 1

    def look(self, script, *options, **more):
        """Runs a script with gray letters as the test wants them. Off, there is no gray at all."""
        file = self.card / ".crosspoint/settings.json"
        given = json.loads(file.read_text()) if file.exists() else {}
        self.settings(**{**given, "textAntiAliasing": self.gray})
        run = self.run_script(script, *options, **more)
        if not self.gray:
            self.assertOnlyBlackAndWhite(run)
        return run

    @staticmethod
    def word_at(run, shot, place):
        """The word under a finger on the text of a page."""
        x, y = place
        for word in run.text(shot):
            if word["x"] <= x <= word["x"] + width(BODY, word["text"]) and -26 < y - word["baseline"] < 8:
                return word
        raise AssertionError(f"no word at {place}")

    def press(self, start, word):
        """The script that touches a word on the screen `start` leads to."""
        run = self.run_script(start + "idle\nwait 300\ntext found\nshot found\n")
        found = [piece for piece in run.pieces("found") if piece["text"] == word]
        self.assertTrue(found, f"{word!r} isn't on the screen: {run.said('found')[-300:]}")
        return f"tap {found[-1]['x'] + 10} {found[-1]['baseline'] - 6}\nidle\nwait 1500\n"

    def keep_words(self, start, first, last=None):
        """The script that keeps words of the page that `start` leads to: one, or all to `last` where one movement can."""
        hold = "hold {} {} 700\nidle\nwait 500\n".format(*first)
        said = self.run_script(start + hold + "text held\n").said("held")
        keep = next(name for name in ("Keep", "Clip") if name in said)  # its name before the toolbar was built
        if last and keep == "Keep":
            hold = "drag2 {} {} {} {} 700 600\nidle\nwait 500\n".format(*first, *last)
        return hold + self.press(start + hold, keep)


def both_letters(test):
    """The test runs once with gray letters and once without."""

    @functools.wraps(test)
    def twice(self):
        for self.gray in (1, 0):
            with self.subTest(gray_letters=bool(self.gray)):
                test(self)

    return twice
