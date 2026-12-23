"""The first page of an EPUB: the label, the title in lines of different sizes, and what is under it.

Positions are pixels on the glass. The reader sets a page from the top down and moves type of the body's
size or smaller to its own lines, so a place is kept by the room above it. What the reader can't do:
its page ends at 719, so everything from the byline down stands 46 pixels higher than in the design.
"""

import math
import re
import runpy
from functools import lru_cache
from html import escape
from pathlib import Path

from PIL import ImageFont

from .pictures import png
from .sheet import DISPLAY, LINE, WIDTH
from .words import shorten, squeeze, tag

BIG, MID, SMALL = 34, 25, 14
# The reader's type size, the smallest that it does not move to its own lines, and that of the facts.
BODY, FREE, META = 15, 16, 13
LINKING = set("""a an the and or nor but if so as at by for from in into is it its of off on onto our over per than that
their to under up upon via was we were when with within without your you are be do does did has have had how not""".split())
# How the title is tried: the size of its important words, the most lines, and whether the rule under it
# goes to save room. Sizes under 25 are for titles that would not fit otherwise.
TRIES = [(BIG, 3, False), (MID, 3, False), (MID, 5, False), (MID, 5, True), (20, 4, False), (20, 6, True),
         (17, 6, True), (SMALL, 9, True)]

TOP, FOOT = 30, 719  # Where the reader's text area starts and ends.
HEAD, LABEL, HEAD_RULE, TITLE = 44, 82, 100, 146  # The double rule, the label, the short rule, the first capitals.
BETWEEN = 22  # From a line of the title to the capitals of the next.
TITLE_RULE, STANDFIRST, CLOSE_STANDFIRST = 30, 76, 48  # From the title's last line.
BYLINE, FACTS_RULE, FACTS, CLOSING = 606, 657, 691, 709
LAMP, LAMP_CENTER, SMALL_LAMP = 128, 496, 73
CELL_EDGES = 10  # Left and right of the words in one of the two facts.
# From the top of a line to its baseline.
ASCENT = {"label": 20, "standfirst": 34, "byline": 32}
SURE = 0.985  # Of the page's width: the reader rounds every letter to its own pixels.
LAMP_FILE = "images/lamp.png"
ORNAMENTS = Path(__file__).resolve().parents[2] / "scripts/lamplight/ornaments.py"


def pixels(points: float) -> float:
    return points * 150 / 72


def step(points: float) -> int:
    """From one line of a paragraph to the next."""
    return max(LINE, int(pixels(points) * 1.1 + 0.5))


class Face:
    """A font, for measuring lines. Letters are hinted at each size, as on the reader, so wider than on paper."""

    def __init__(self, path: Path):
        self.path = str(path)
        self.sizes: dict[float, ImageFont.FreeTypeFont] = {}

    def width(self, text: str, points: float) -> float:
        if points not in self.sizes:
            self.sizes[points] = ImageFont.truetype(self.path, pixels(points), layout_engine=ImageFont.Layout.BASIC)
        return self.sizes[points].getlength(text)

    def fits(self, text: str, points: float) -> bool:
        return self.width(text, points) <= WIDTH * SURE

    def lines(self, text: str, points: float, share: float = SURE) -> list[str]:
        """The text in as few lines as `share` of the page's width allows. The reader never divides centered words."""
        gap, used, lines = self.width(" ", points), 0.0, []
        for word in text.split():
            wide = self.width(word, points)
            if lines and used + gap + wide <= WIDTH * share:
                lines[-1] += f" {word}"
                used += gap + wide
            else:
                lines.append(word)
                used = wide
        return lines

    def set(self, text: str, points: float) -> list[str]:
        """What the reader gets: the whole text, or its lines when it is too close to say how many it would make."""
        lines = self.lines(text, points)
        if len(lines) == len(self.lines(text, points, 2 - SURE)):
            return [text] if text else []
        for share in range(96, 40, -2):  # The narrowest page that takes as few lines makes them the most even.
            even = self.lines(text, points, share / 100)
            if len(even) > len(lines):
                break
            lines = even
        return lines


class Faces:
    def __init__(self, fonts: Path):
        self.text = Face(fonts / "LamplightDay" / "LamplightDay-Regular.ttf")
        self.title = Face(fonts / "LamplightDisplay" / "LamplightDisplay-Regular.ttf")
        self.italic = Face(fonts / "LamplightDay" / "LamplightDay-Italic.ttf")
        self.byline = Face(fonts / "LamplightDay" / "LamplightDay-BoldItalic.ttf")
        self.night = Face(fonts / "LamplightNight" / "LamplightNight-Regular.ttf")

    def address(self, text: str) -> list[str]:
        """The lines of a web address. The reader would add hyphens, which are wrong in one.

        A line ends after a slash or before another sign, and inside a name only when that is too long for a line.
        """
        lines = [""]
        for part in re.findall(r"[^/]?[^/._?&#%-]*/*", text):
            for piece in [part] if self._one_line(part) else re.findall("%..|.", part):
                if self._one_line(lines[-1] + piece):
                    lines[-1] += piece
                else:
                    lines.append(piece)
        return lines

    def _one_line(self, text: str) -> bool:
        return self.text.fits(text, BODY) and self.night.fits(text, BODY)


def capital(points: float) -> int:
    """How tall a capital is."""
    return round(pixels(points) * 0.637)


def linking(word: str) -> bool:
    return word.lower().strip(".,:;!?'’‘\"“”()") in LINKING


def splits(words: list[str], light: list[bool], face: Face, points: int, most: int) -> list[list[list]]:
    """Every way to set the words in at most `most` lines that fit the page. Lines of only light words are small."""
    if not words:
        return [[]]
    found = []
    for n in range(1, len(words) + 1 if most else 1):
        text = " ".join(words[:n])
        tall = min(SMALL, points) if all(light[:n]) else points
        if not face.fits(text.upper(), tall):
            break
        found += [[[text, tall], *rest] for rest in splits(words[n:], light[n:], face, points, most - 1)]
    return found


def looks(lines: list[list], face: Face) -> tuple:
    """Smaller is better: no line ends on a linking word, those words are small, and the lines are even."""
    big = [text for text, points in lines if points > SMALL]
    wide = [face.width(text.upper(), BIG) for text in big]
    small = [text for text, points in lines if points == SMALL and big]
    hanging = sum(linking(text.split()[-1]) for text in big[:-1]) + (bool(big) and lines[-1][1] == SMALL)
    beside = sum(one[1] == other[1] == SMALL for one, other in zip(lines, lines[1:])) if big else 0
    return hanging + beside, -sum(len(text.split()) for text in small), len(lines), max(wide or [0]) - min(wide or [0])


def baselines(lines: list[list]) -> list[int]:
    """Where the title's lines stand."""
    places = [TITLE + capital(lines[0][1])]
    for _, points in lines[1:]:
        places.append(places[-1] + BETWEEN + capital(points))
    return places


class Opener:
    """The page for one title. `stack` is the title as [words, points] lines, also for the catalog."""

    def __init__(self, title: str, standfirst: str, byline: str, faces: Faces):
        self.faces, self.byline = faces, squeeze(byline)
        self.names = len(faces.byline.lines(self.byline, BODY))
        self.floor = BYLINE - (self.names - 1) * LINE - capital(BODY) if self.names else FACTS_RULE
        words = squeeze(title).split()
        for limit in (1000, 200, 150, 100, 50, 0):  # A standfirst too long for the page is cut short.
            self.standfirst = shorten(squeeze(standfirst), limit) if limit else ""
            self.under = len(faces.italic.lines(self.standfirst, FREE))
            if self._choose(words):
                return
        raise ValueError("the title and the byline are too long for one page")

    def _choose(self, words: list[str]) -> bool:
        face = self.faces.title
        light = [linking(word) for word in words]
        light = light if not all(light) else [False] * len(words)  # "To be or not to be"
        fits = next((size for size in range(SMALL, 5, -1) if all(face.fits(word.upper(), size) for word in words)), 6)
        for points, most, self.close in [*TRIES, (fits, 9, True)]:
            stacks = [lines for lines in splits(words, light, face, points, most)
                      if self._last(lines, self.close) <= self.floor - 30]
            if stacks:
                self.stack = min(stacks, key=lambda lines: looks(lines, face))
                return True
        return False

    def _last(self, lines: list[list], close: bool) -> int:
        """The last baseline above the byline."""
        last = baselines(lines)[-1]
        return last + (CLOSE_STANDFIRST if close else STANDFIRST) + (self.under - 1) * step(FREE) if self.under else last

    def page(self, label: str, facts: tuple[str, str]) -> tuple[str, dict[str, bytes]]:
        """The markup, and the pictures it needs."""
        pen = Pen()
        pen.rule(HEAD, 2)
        pen.rule(HEAD + 6, 1)
        pen.text("label", [label], LABEL, FREE)
        pen.rule(HEAD_RULE, 1, short=True)
        for (text, points), place in zip(self.stack, baselines(self.stack)):
            pen.title(text, points, place)
        last = baselines(self.stack)[-1]
        if not self.close:
            pen.rule(last + TITLE_RULE, 1, short=True)
        if self.standfirst:
            first = last + (CLOSE_STANDFIRST if self.close else STANDFIRST)
            pen.text("standfirst", self.faces.italic.set(self.standfirst, FREE), first, FREE, self.under)
        self._lamp(pen, self._last(self.stack, self.close) + 12)
        if self.byline:
            names = self.faces.byline.set(self.byline, BODY)
            pen.text("byline", names, BYLINE - (self.names - 1) * LINE, BODY, self.names)
        pen.rule(FACTS_RULE, 1)
        pen.facts(self._even(facts))
        pen.rule(CLOSING + 4, 2)
        return "\n".join(['<div class="opener">', *pen.out, "</div>"]), pen.images

    def _even(self, cells: tuple[str, str]) -> list[str]:
        """Spaces around the shorter one, if both keep their one line then."""
        wide = [self.faces.italic.width(cell, META) for cell in cells]
        gap = self.faces.italic.width("\xa0", META)
        sides = ["\xa0" * round((max(wide) - own) / 2 / gap) for own in wide]
        even = [side + cell + side for side, cell in zip(sides, cells)]
        return list(cells) if wrapped(even, self.faces) else even

    def _lamp(self, pen: "Pen", above: int) -> None:
        """The lamp at its place in the design, or in the middle of the room that a long text leaves."""
        room = self.floor - above
        if above + 16 <= LAMP_CENTER - LAMP // 2 and self.floor >= LAMP_CENTER + LAMP // 2 + 16:
            pen.lamp(LAMP_CENTER, LAMP)
        elif room >= SMALL_LAMP + 32:
            pen.lamp((above + self.floor) // 2, LAMP if room >= LAMP + 32 else SMALL_LAMP)


class Pen:
    """Writes the page from the top down. `y` is where the reader would put the next thing."""

    def __init__(self) -> None:
        self.y, self.out, self.images = TOP, [], {}

    def _add(self, name: str, inside: str, top: int, bottom: int, more: str = "", around: str = "") -> None:
        if top < self.y:
            raise ValueError(f"the opener's {name} is {self.y - top} pixels too low")
        style = f' style="{more}margin-top: {top - self.y}px"'
        self.out.append(around.format(f'<p class="{name}"{style}>{inside}</p>') if around else
                        f'<p class="{name}"{style}>{inside}</p>')
        self.y = bottom

    def rule(self, y: int, weight: int, short: bool = False) -> None:
        """The reader keeps 4 pixels free under a rule."""
        name = "short" if short else "thick" if weight == 2 else "thin"
        self._add(name, "", y, y + weight + 4, around='<div class="narrow">{}</div>' if short else "")

    def text(self, name: str, parts: list[str], baseline: int, points: int, lines: int = 1) -> None:
        top = baseline - ASCENT[name]
        self._add(name, "<br/>".join(escape(part, quote=False) for part in parts), top, top + lines * step(points))

    def title(self, text: str, points: int, baseline: int) -> None:
        """A line of the title. Type smaller than FREE stands between two spaces of FREE, which hold its place."""
        own = round(points / DISPLAY)
        line = max(own, FREE)
        inside = escape(text, quote=False)
        if own < line:
            inside = f'\xa0<span style="font-size: {own / line:.3f}em">{inside}</span>\xa0'
        top = baseline - round(pixels(line))
        self._add("title", inside, top, top + step(line), f"font-size: {line / BODY:.3f}em; ")

    def lamp(self, center: int, side: int) -> None:
        top = center - side // 2
        self.images[LAMP_FILE] = lamp(side)
        self._add("lamp" if side == LAMP else "little", f'<img src="{LAMP_FILE}" alt=""/>', top, top + side,
                  around='<div class="narrow">{}</div>')

    def facts(self, cells: list[str]) -> None:
        """Two cells. The reader draws a rule under a table's row, which is the first of the closing double rule."""
        inside = "".join(f"<td>{escape(cell, quote=False)}</td>" for cell in cells)
        self.out.append(f'<table class="facts"><tr>{inside}</tr></table>')
        self.y = CLOSING + 3


def foot(page, faces: Faces) -> int:
    """Where an opener ends on the glass, added up from its markup the way the reader does it."""
    y = TOP
    for node in page.iter("{*}p", "{*}table"):
        name = "facts" if tag(node) == "table" else node.get("class")
        style = node.get("style", "")
        parts = [node.text or "", *(line.tail or "" for line in node.iter("{*}br"))]
        y += int((re.search(r"margin-top: (\d+)px", style) or [0, 0])[1])
        if name in ("thick", "thin", "short"):
            y += 6 if name == "thick" else 5
        elif name in ("lamp", "little"):
            y += LAMP if name == "lamp" else SMALL_LAMP
        elif name == "facts":
            y += CLOSING + 3 - FACTS_RULE - 5 + LINE * wrapped([cell.text for cell in node.iter("{*}td")], faces)
        elif name == "title":
            sizes = [float(re.search(r"font-size: ([\d.]+)em", part.get("style"))[1]) for part in node.iter()]
            letters = BODY * math.prod(sizes) * DISPLAY
            y += step(BODY * sizes[0]) * len(faces.title.lines("".join(node.itertext()).upper(), letters))
        elif name == "byline":
            y += LINE * sum(len(faces.byline.lines(part, BODY)) for part in parts)
        else:
            y += step(FREE) * sum(len(faces.italic.lines(part, FREE)) for part in parts)
    return y


def wrapped(cells: list[str], faces: Faces) -> bool:
    """Whether one of the facts takes a second line.

    The reader measures them in the body's type. Each gets its share of the page, or if that is too little for both,
    the room for its longest word and a share of the rest. It never breaks a line at a no-break space.
    """
    whole = [faces.text.width(cell, BODY) + CELL_EDGES for cell in cells]
    least = [max(faces.text.width(word, BODY) for word in cell.split(" ")) + CELL_EDGES for cell in cells]
    if sum(whole) <= WIDTH:
        room = [WIDTH * own / sum(whole) for own in whole]
    else:
        rest = max(0, WIDTH - sum(least)) / max(1, sum(whole) - sum(least))
        room = [low + rest * (own - low) for own, low in zip(whole, least)]
    return any(faces.italic.width(cell, META) > own * SURE - CELL_EDGES for cell, own in zip(cells, room))


@lru_cache(maxsize=2)
def lamp(side: int) -> bytes:
    """The lamp that is on the reader's own screens, black on white."""
    drawing = runpy.run_path(str(ORNAMENTS))
    return png(drawing["draw"](drawing["lamp"](), side).point(lambda value: 255 - value).convert("1"))
