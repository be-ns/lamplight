"""Pictures for a 4-gray page: photographs, wide tables, QR codes and hand-made redraws."""

import io
import json
import math
from collections.abc import Callable
from html import escape
from pathlib import Path

import segno
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageOps

from .fetch import Missing
from .sheet import HEIGHT, LINE, PICTURE_HEIGHT, WIDTH
from .words import count

CAPTION_LETTERS = 30  # A safe number of italic letters on one caption line.
READABLE = range(26, 15, -2)  # Letter sizes tried for a table picture, in pixels.
AXIS_SHARE = 0.03
UNREADABLE = (OSError, ValueError, SyntaxError, Image.DecompressionBombError)


def fit(data: bytes, tall: int = PICTURE_HEIGHT) -> tuple[bytes, bool]:
    """A gray JPEG as wide as the page, and whether it was turned on its side.

    The type is read from the bytes. Pictures are never enlarged: a small one gets white margins,
    and a wide one is only turned when that shows more of it.
    """
    picture = ImageOps.exif_transpose(Image.open(io.BytesIO(data)))
    if picture.has_transparency_data:
        paper = Image.new("RGBA", picture.size, "white")
        picture = Image.alpha_composite(paper, picture.convert("RGBA"))
    picture = picture.convert("L")
    turned = picture.width > 1.6 * picture.height and picture.width > WIDTH
    room = (tall, WIDTH) if turned else (WIDTH, tall)
    scale = min(room[0] / picture.width, room[1] / picture.height, 1)
    size = [max(1, round(side * scale)) for side in picture.size]
    picture = picture.resize(size, Image.Resampling.LANCZOS)
    dark, light = picture.getextrema()
    if light - dark > 24:  # A nearly flat picture has no contrast to stretch, only noise.
        picture = ImageOps.autocontrast(picture, cutoff=0.5)
    picture = picture.filter(ImageFilter.UnsharpMask(radius=1, percent=60, threshold=2))
    if turned:
        picture = picture.transpose(Image.Transpose.ROTATE_90)
    out = io.BytesIO()
    # The firmware shows a progressive JPEG at an eighth of its size, so this must stay baseline.
    on_page(picture).save(out, "JPEG", quality=85, progressive=False)
    return out.getvalue(), turned


def on_page(picture: Image.Image) -> Image.Image:
    """The picture in the middle of a white strip as wide as the page, so width 100% shows it 1:1."""
    page = Image.new(picture.mode, (WIDTH, picture.height), "white")
    page.paste(picture, ((WIDTH - picture.width) // 2, 0))
    return page


def png(picture: Image.Image) -> bytes:
    out = io.BytesIO()
    picture.save(out, "PNG", optimize=True)
    return out.getvalue()


def qr(text: str) -> bytes:
    """A QR code of about 240 pixels, in black and white."""
    rows = [bytes(row) for row in segno.make(text, micro=False, error="m").matrix]
    side = len(rows) + 8  # Four quiet modules on every side.
    code = Image.new("1", (side, side), 1)
    for y, row in enumerate(rows):
        for x, dark in enumerate(row):
            if dark:
                code.putpixel((x + 4, y + 4), 0)
    scale = max(3, 240 // side)
    return png(on_page(code.resize((side * scale, side * scale), Image.Resampling.NEAREST)))


def table(rows: list[list[str]], header: bool, regular: Path, bold: Path) -> list[bytes] | None:
    """A wide table as one or more pictures on their side, or None when it can't be made readable."""
    long, gap = PICTURE_HEIGHT, 14
    columns = len(rows[0])
    for size in READABLE:
        plain, strong = (ImageFont.truetype(str(font), size) for font in (regular, bold))
        faces = [strong if header and i == 0 else plain for i in range(len(rows))]
        narrow = [max(face.getlength(word) for face, row in zip(faces, rows) for word in row[c].split() or [""])
                  for c in range(columns)]
        wanted = [max(face.getlength(row[c]) for face, row in zip(faces, rows)) for c in range(columns)]
        spare = long - gap * (columns - 1) - sum(narrow)
        if spare < 0:
            continue
        share = min(1, spare / max(1, sum(wanted) - sum(narrow)))
        widths = [n + (w - n) * share for n, w in zip(narrow, wanted)]
        step = round(size * 1.25)
        cells = [[wrap(cell, face, width + 1) for cell, width in zip(row, widths)] for face, row in zip(faces, rows)]
        heights = [max(len(cell) for cell in row) * step + 8 for row in cells]
        top = heights[0] + 2 if header else 0
        if top + max(heights[header:], default=0) <= WIDTH:
            break
    else:
        return None
    numbers = [all(not row[c] or row[c][0] in "0123456789-–−+£$€~<>" for row in rows[header:]) for c in range(columns)]

    def draw(lines: list[int]) -> bytes:
        """These rows under the header, turned on their side."""
        sheet = Image.new("L", (long, min(WIDTH, top + sum(heights[i] for i in lines) + 1)), 255)
        pen, y = ImageDraw.Draw(sheet), 0
        for i in ([0] if header else []) + lines:
            x = 0.0
            for c, cell in enumerate(cells[i]):
                for n, text in enumerate(cell):
                    left = x + widths[c] - faces[i].getlength(text) if numbers[c] else x
                    pen.text((left, y + 2 + n * step), text, fill=0, font=faces[i])
                x += widths[c] + gap
            y += heights[i]
            thick = 2 if header and i == 0 else 1
            pen.rectangle((0, y - 1, long, y - 2 + thick), fill=0)
            y += 2 if header and i == 0 else 0
        return png(on_page(sheet.transpose(Image.Transpose.ROTATE_90)))

    pages, lines, used = [], [], top
    for i in range(int(header), len(rows)):
        if lines and used + heights[i] > WIDTH:
            pages.append(draw(lines))
            lines, used = [], top
        lines.append(i)
        used += heights[i]
    return pages + [draw(lines)]


def wrap(text: str, face, width: float) -> list[str]:
    lines = [""]
    for word in text.split():
        longer = f"{lines[-1]} {word}".strip()
        if lines[-1] and face.getlength(longer) > width:
            lines.append(word)
        else:
            lines[-1] = longer
    return lines


def redraw(folder: Path, name: str) -> tuple[bytes | None, str]:
    """A hand-made redraw of a chart and an empty string, or None and why it is not used.

    <name>.png is the drawing, <name>.json the values it was drawn from and <name>.second.json
    a second reading of the original by someone who did not see the first. Both hold
    {"axis": [lowest, highest], "values": {"2010": 14.2}}.
    """
    drawing = folder / f"{name}.png"
    if not drawing.exists():
        return None, ""
    try:
        with Image.open(drawing) as picture:
            if picture.format != "PNG" or picture.mode != "1" or picture.width != WIDTH:
                return None, f"the redraw {name} must be a 1-bit PNG, {WIDTH} pixels wide"
            if picture.height > PICTURE_HEIGHT:
                return None, f"the redraw {name} is taller than {PICTURE_HEIGHT} pixels"
            picture.load()
        first, second = (json.loads((folder / f"{name}{end}").read_text()) for end in (".json", ".second.json"))
        low, high = first["axis"]
        if not first["values"] or first["values"].keys() != second["values"].keys():
            return None, f"the two readings of {name} don't name the same values"
        # NaN fails every comparison, so it counts as too far apart.
        off = [key for key, value in first["values"].items()
               if not abs(value - second["values"][key]) <= AXIS_SHARE * abs(high - low)]
    except FileNotFoundError as error:
        return None, f"the redraw {name} has no {Path(error.filename).name}"
    except (KeyError, TypeError, AttributeError, *UNREADABLE) as error:
        return None, f"the redraw {name} can't be read: {error!r}"
    if off:
        return None, f"the two readings of {name} are more than 3% of the axis apart at {', '.join(off)}"
    return drawing.read_bytes(), ""


class Pictures:
    """The picture files of one EPUB, and the markup that shows them."""

    def __init__(self, load: Callable[[str], bytes], name: str, fonts: Path, redraws: Path):
        self.load, self.name, self.fonts, self.redraws = load, name, fonts, redraws
        self.files: dict[str, bytes] = {}
        self.notes: list[str] = []
        self.seen = 0

    def picture(self, address: str, alt: str, caption: str) -> str:
        self.seen += 1
        name = f"{self.name}-{self.seen}"
        lines = math.ceil(len(caption) / CAPTION_LETTERS)
        room = HEIGHT - lines * LINE - 12  # The caption stays on the picture's page if that costs little.
        try:
            data, turned = fit(self.load(address), min(PICTURE_HEIGHT, room) if room >= 480 else PICTURE_HEIGHT)
        except (Missing, *UNREADABLE) as error:
            reason = "press can't read this kind of picture" if not isinstance(error, Missing) else error
            self.notes.append(f"picture {name} left out: {reason}")
            return made(f"Picture not available. {alt}".strip()) + captioned(caption)
        shown = self._img("jpg", data, alt) + captioned(caption)
        drawing, reason = redraw(self.redraws, name)
        if reason:
            self.notes.append(reason)
        if drawing:
            return (plate(self._img("png", drawing, alt) + made("Redrawn. Next page: the original.")) + plate(shown))
        return plate(shown) if turned else shown

    def table(self, rows: list[list[str]], header: bool, caption: str) -> str:
        """A table too wide for the page: pictures on their side, or one paragraph a cell."""
        regular, bold = (self.fonts / "LamplightDay" / f"LamplightDay-{style}.ttf" for style in ("Regular", "Bold"))
        pages = table(rows, header, regular, bold)
        words = count(" ".join(" ".join(row) for row in rows))
        if pages is None:
            self.notes.append("a table too large for a picture was set as text")
            return "".join(as_text(rows, header)) + captioned(caption)
        shown = [self._img("png", page, "Table", 0 if i else words) for i, page in enumerate(pages)]
        shown[-1] += captioned(caption)
        return "".join(map(plate, shown))

    def code(self, title: str, address: str) -> str:
        """Something that plays or moves on the page: here its title and a QR code to it.

        The title is a heading because the firmware keeps a heading on the page of its picture.
        """
        return f'<h4 class="made">{escape(title)}</h4>' + self._img("png", qr(address), f"QR code for {address}")

    def _img(self, ending: str, data: bytes, alt: str, words: int = 0) -> str:
        """`words` is how many words of the page the picture carries, for the word count."""
        name = f"images/{len(self.files) + 1:02d}.{ending}"
        self.files[name] = data
        carried = f' data-words="{words}"' if words else ""
        return f'<div><img src="{name}" alt="{escape(alt)}"{carried}/></div>'


def plate(markup: str) -> str:
    return f'<div class="plate">{markup}</div>'


def captioned(text: str) -> str:
    return f'<p class="caption">{escape(text)}</p>' if text else ""


def made(text: str) -> str:
    """Words of press's own, which don't count as the author's."""
    return f'<p class="caption made">{escape(text)}</p>' if text else ""


def as_text(rows: list[list[str]], header: bool) -> list[str]:
    names = rows[0] if header else [""] * len(rows[0])
    lines = [f'<p class="open">{escape("; ".join(filter(None, names)))}</p>'] if header else []
    for row in rows[header:]:
        lines.append(f'<p class="source"><strong>{escape(row[0])}</strong></p>')
        for name, cell in zip(names[1:], row[1:]):
            label = f'<span class="made">{escape(name)}: </span>' if name else ""
            lines += [f'<p class="open">{label}{escape(cell)}</p>'] if cell else []
    return lines
