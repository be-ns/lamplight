"""Writing an EPUB the firmware can open."""

import io
import re
import uuid
import zipfile
import zlib
from dataclasses import dataclass, field, replace
from functools import lru_cache
from html import escape
from pathlib import Path

import lxml.etree
from fontTools import subset
from fontTools.ttLib import TTFont

from . import files
from .sheet import DISPLAY, STYLE
from .words import tag

XHTML = """<?xml version="1.0" encoding="utf-8"?>
<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops" xml:lang="en" lang="en">
<head><title>{title}</title><link rel="stylesheet" type="text/css" href="style.css"/></head>
<body>
{body}
</body>
</html>
"""
CONTAINER = """<?xml version="1.0" encoding="utf-8"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
<rootfiles><rootfile full-path="content.opf" media-type="application/oebps-package+xml"/></rootfiles>
</container>
"""
TYPES = {".xhtml": "application/xhtml+xml", ".css": "text/css", ".jpg": "image/jpeg", ".png": "image/png",
         ".ttf": "font/ttf"}


@dataclass
class Book:
    title: str
    authors: list[str]
    address: str  # Where it came from. It also makes the identifier.
    published: str
    display_text: str  # Everything set in the display face, so the font can be cut down to it.
    label: str  # Set in small bold capitals on the opener.
    pages: list[tuple[str, str, str]]  # Name, label in the contents, markup.
    images: dict[str, bytes] = field(default_factory=dict)


@lru_cache(maxsize=2)
def _font(path: Path) -> bytes:
    return path.read_bytes()


def cut_font(path: Path, text: str, larger: float = DISPLAY, ascent: float = 1, tracking: float = 0) -> bytes:
    """The font with only the letters it is used for: a few kilobytes instead of 270.

    Letters are drawn `larger` than their size says, `ascent` is the room above the baseline in parts of that
    size, and `tracking` the room added after every letter in parts of the drawn size.
    """
    font = TTFont(io.BytesIO(_font(path)), recalcTimestamp=False)
    options = subset.Options(notdef_outline=True, name_IDs=["*"], layout_features=["kern", "liga"])
    cutter = subset.Subsetter(options)
    cutter.populate(text=text + text.upper() + " \xa0H")  # The firmware measures capitals by H.
    cutter.subset(font)
    square = font["head"].unitsPerEm
    font["head"].unitsPerEm = round(square / larger)
    font["hhea"].ascent = font["OS/2"].sTypoAscender = round(square / larger * ascent)
    for name, (width, left) in font["hmtx"].metrics.items():
        font["hmtx"][name] = (width + round(tracking * square), left)
    out = io.BytesIO()
    font.save(out)
    return out.getvalue()


def write(path: Path, book: Book, fonts: Path) -> None:
    """The same book always gives the same bytes, so an unchanged file is not copied again."""
    book, headings = with_sections(book)
    contents = {
        "fonts/Display-Regular.ttf": cut_font(fonts / "LamplightDisplay" / "LamplightDisplay-Regular.ttf",
                                              book.display_text),
        # 10 of 16 points: the reader moves type under 16 to its own lines. Capitals 1.6 pixels apart.
        "fonts/Label.ttf": cut_font(fonts / "LamplightDay" / "LamplightDay-Bold.ttf", book.label, 10 / 16, 0.6, 0.077),
        "style.css": STYLE.encode()}
    contents |= {f"{name}.xhtml": XHTML.format(title=escape(label), body=markup).encode()
                 for name, label, markup in book.pages}
    contents |= book.images
    contents["nav.xhtml"] = _nav(book, headings).encode()
    data = io.BytesIO()
    with zipfile.ZipFile(data, "w", zipfile.ZIP_DEFLATED) as out:
        _add(out, "mimetype", b"application/epub+zip", zipfile.ZIP_STORED)
        _add(out, "META-INF/container.xml", CONTAINER.encode())
        _add(out, "content.opf", _package(book, list(contents)).encode())
        for name, body in contents.items():
            _add(out, name, body, zipfile.ZIP_STORED if name.startswith("images/") else zipfile.ZIP_DEFLATED)
    files.write(path, data.getvalue())


def read(path: Path) -> tuple[dict[str, str], dict[str, bytes]]:
    """The facts and files of a book press wrote: its title, source and date, and every part by name.

    Raises ValueError if it can't be read.
    """
    try:
        with zipfile.ZipFile(path) as book:
            parts = {name: book.read(name) for name in book.namelist()}
        package = lxml.etree.fromstring(parts["content.opf"])
    except (OSError, KeyError, zipfile.BadZipFile, zlib.error, lxml.etree.XMLSyntaxError) as error:
        raise ValueError(f"{path.name} can't be read: {error}") from error
    return {tag(fact): fact.text or "" for fact in package.iter("{http://purl.org/dc/elements/1.1/}*")}, parts


def _add(out: zipfile.ZipFile, name: str, data: bytes, how: int = zipfile.ZIP_DEFLATED) -> None:
    entry = zipfile.ZipInfo(name, (2000, 1, 1, 0, 0, 0))
    entry.compress_type = how
    entry.external_attr = 0o644 << 16
    out.writestr(entry, data)


def with_sections(book: Book) -> tuple[Book, dict[str, list[tuple[str, str]]]]:
    """An id on every heading of an article, and by page the ids with their headings, for the table of contents."""
    pages, headings = [], {}
    for name, label, markup in book.pages:
        if name == "text":
            found = headings[name] = []

            def mark(heading: re.Match) -> str:
                given = heading[1] or f"s{len(found) + 1}"
                found.append((given, " ".join(re.sub("<[^>]*>", "", heading[2]).split())))
                return f'<h2 id="{given}">{heading[2]}</h2>'

            markup = re.sub(r'<h2(?: id="([^"]*)")?>(.*?)</h2>', mark, markup, flags=re.DOTALL)
        pages.append((name, label, markup))
    return replace(book, pages=pages), headings


def _nav(book: Book, headings: dict[str, list[tuple[str, str]]]) -> str:
    lines = []
    for name, label, _ in book.pages:
        inner = "".join(f'<li><a href="{name}.xhtml#{given}">{text}</a></li>\n' for given, text in headings.get(name, []))
        inner = f"\n<ol>\n{inner}</ol>" if inner else ""
        lines.append(f'<li><a href="{name}.xhtml">{escape(label)}</a>{inner}</li>')
    items = "\n".join(lines)
    return XHTML.format(title="Contents", body=f'<nav epub:type="toc"><ol>\n{items}\n</ol></nav>')


def _package(book: Book, names: list[str]) -> str:
    identifier = uuid.uuid5(uuid.NAMESPACE_URL, book.address)
    people = "".join(f"<dc:creator>{escape(name)}</dc:creator>\n" for name in book.authors)
    day = f"<dc:date>{book.published}</dc:date>\n" if book.published else ""
    ids = {name: f"i{i}" for i, name in enumerate(names)}
    items = "\n".join(f'<item id="{ids[name]}" href="{name}" media-type="{TYPES[Path(name).suffix]}"'
                      + (' properties="nav"/>' if name == "nav.xhtml" else "/>") for name in names)
    spine = "\n".join(f'<itemref idref="{ids[name + ".xhtml"]}"/>' for name, _, _ in book.pages)
    return f"""<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="id" xml:lang="en">
<metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
<dc:identifier id="id">urn:uuid:{identifier}</dc:identifier>
<dc:title>{escape(book.title)}</dc:title>
{people}<dc:language>en</dc:language>
<dc:source>{escape(book.address)}</dc:source>
{day}<meta property="dcterms:modified">{book.published or "2000-01-01"}T00:00:00Z</meta>
</metadata>
<manifest>
{items}
</manifest>
<spine>
{spine}
</spine>
</package>
"""
