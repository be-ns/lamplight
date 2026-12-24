"""The first page of an EPUB: the title in lines of different sizes, and what is under it."""

import math
from html import escape
from pathlib import Path

from PIL import ImageFont

from .sheet import HEIGHT, LINE, WIDTH
from .words import squeeze

BIG, MID, SMALL = 34, 25, 14
BODY = 15
LINKING = set("""a an the and or nor but if so as at by for from in into is it its of off on onto our over per than that
their to under up upon via was we were when with within without your you are be do does did has have had how not""".split())


def pixels(points: float) -> float:
    return points * 150 / 72


class Face:
    """The display face, for measuring how wide a line of capitals is."""

    def __init__(self, path: Path):
        self.font = ImageFont.truetype(str(path), 1000)

    def width(self, text: str, points: float) -> float:
        return self.font.getlength(text.upper()) * pixels(points) / 1000


def stack(title: str, face: Face, room: int) -> list[list]:
    """The title as [words, points] lines. Important words are large, linking words small.

    Sizes are tried from the largest until the stack is no taller than `room`.
    """
    words = squeeze(title).split()
    small = {word for word in words if word.lower().strip(".,:;!?'’‘\"“”()") in LINKING}
    small = small if small != set(words) else set()  # "To be or not to be" has only linking words.
    lines = []
    for size in (BIG, MID, 20, 17, SMALL):
        lines = []
        for word in words:
            points = SMALL if word in small else size
            if lines and lines[-1][1] == points and face.width(f"{lines[-1][0]} {word}", points) <= WIDTH:
                lines[-1][0] += f" {word}"
                continue
            if points == BIG and face.width(word, points) > WIDTH:
                points = MID
            if face.width(word, points) > WIDTH:
                points = max(6, math.floor(points * WIDTH / face.width(word, points)))
            lines.append([word, points])
        if sum(height(points) for _, points in lines) <= room:
            break
    return lines


def height(points: float) -> int:
    """A line's height on the reader."""
    return round(pixels(points) * LINE / pixels(BODY))


def below(standfirst: str, byline: str) -> int:
    """How high everything under the title is, with the frame. Italic lines hold about 30 letters."""
    lines = math.ceil(len(standfirst) / 30) + math.ceil(len(byline) / 30) + 1
    return lines * LINE + 90


def room_for_title(standfirst: str, byline: str) -> int:
    """What the page has left for the title, and enough for a few lines in any case."""
    return max(160, HEIGHT - below(standfirst, byline))


def page(lines: list[list], standfirst: str, byline: str, facts: str) -> str:
    """The title near the top and the byline at the foot, with room for an ornament between them."""
    spare = max(0, HEIGHT - below(standfirst, byline) - sum(height(points) for _, points in lines))
    out = [f'<div class="opener" style="padding-top: {10 + spare // 4}px">']
    for text, points in lines:
        style = {BIG: ' class="big"', MID: ' class="mid"', SMALL: ' class="small"'}.get(points)
        style = style or f' class="mid" style="font-size: {pixels(points) / pixels(BODY):.2f}em"'
        out.append(f"<p{style}>{escape(text, quote=False)}</p>")
    if standfirst:
        out.append(f'<p class="standfirst">{escape(standfirst, quote=False)}</p>')
    foot = [("byline", byline)] if byline else []
    foot.append(("facts" if byline else "byline", facts))
    for i, (name, text) in enumerate(foot):
        room = "" if i else f' style="margin-top: {LINE + spare * 3 // 4}px"'
        out.append(f'<p class="{name}"{room}>{escape(text, quote=False)}</p>')
    return "\n".join(out + ["</div>"])
