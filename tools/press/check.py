"""Checks a card folder before it goes to the reader: fonts, catalogs, file names, limits and every EPUB.

A check has to answer with sentences, whatever is wrong. So where it reads files that may be damaged
in any way, it catches every kind of error.
"""

import io
import json
import re
import zipfile
from datetime import date
from pathlib import Path
from posixpath import splitext
from urllib.parse import unquote

import lxml.etree
from fontTools.ttLib import TTFont
from PIL import Image

from . import catalog, epub, opener, sheet
from .archive import REPORT
from .body import words_in
from .files import in_order
from .lesson import IDEA_WORDS, SECTIONS, page_name
from .words import NAME_LIMIT, count, plain, tag, within

KINDS = {"issue", "special", "notes", "lessons"}
FORMATS = {".jpg": "JPEG", ".png": "PNG"}
FAMILIES = ("LamplightDay", "LamplightNight", "LamplightDisplay")  # The reader has nothing to replace these with.


def check(card: Path) -> list[str]:
    """Everything that is wrong, as plain sentences. An empty list means the card is good."""
    sources = [folder.parent for folder in sorted(card.glob("*/.catalog"))]
    if not sources:
        return [f"no catalog in {card}"]
    found = _fonts(card / ".fonts")
    try:
        faces = opener.Faces(card / ".fonts")
    except OSError as error:
        return found + [f"the fonts can't be read: {error}"]
    for source in sources:
        found += _source(source, faces)
    return found + _report(card)


def _fonts(folder: Path) -> list[str]:
    there = {path.stem for path in folder.glob("*/*.ttf")}
    found = [f"the font {name} is not in .fonts. Run python3 -m press fonts" for name in FAMILIES
             if f"{name}-Regular" not in there]
    for path in sorted(folder.glob("*/*.ttf")):
        if not path.name.startswith("."):
            found += [f"{path.name}: {line}" for line in _font(path.read_bytes())]
    return found


def _font(data: bytes) -> list[str]:
    try:
        with TTFont(io.BytesIO(data)) as font:
            return [] if font.getBestCmap() and len(font["glyf"].glyphs) > 1 else ["the font is empty"]
    except Exception:
        return ["the font can't be read"]


def _load(path: Path, items: str, found: list[str]) -> dict:
    """A catalog file as the reader would accept it, with its list of `items`, or an empty one."""
    try:
        data = path.read_bytes()
        value = json.loads(data)
        if len(data) > catalog.BYTES:
            found.append(f"{path.name} is {len(data)} bytes, more than {catalog.BYTES}")
        if value["version"] != catalog.VERSION:
            found.append(f"{path.name} has version {value['version']}")
        elif not isinstance(value[items], list):
            found.append(f"{path.name} has no list of {items}")
        else:
            return value
    except (OSError, ValueError, KeyError, TypeError) as error:
        found.append(f"{path.name} can't be read: {error!r}")
    return {}


def _fields(item, expected: dict, name: str) -> list[str]:
    if not isinstance(item, dict) or set(item) != set(expected):
        return [f"{name} doesn't have the fields {', '.join(expected)}"]
    return [f"{name}: {key} is not a {kind.__name__}" for key, kind in expected.items() if type(item[key]) is not kind]


def _source(source: Path, faces: opener.Faces) -> list[str]:
    found: list[str] = []
    index = _load(source / ".catalog" / "index.json", "issues", found)
    issues, listed, total = index.get("issues", []), {source / ".catalog" / "index.json"}, 0
    keys = [str(issue.get("key")) for issue in issues if isinstance(issue, dict)]
    found += [f"{key} is listed {keys.count(key)} times" for key in dict.fromkeys(keys) if keys.count(key) > 1]
    for issue in issues:
        wrong = _fields(issue, catalog.ISSUE_FIELDS, "an entry in index.json")
        if wrong:
            found += wrong
            continue
        key = issue["key"]
        path = source / ".catalog" / f"{key}.json"
        listed.add(path)
        part = _load(path, "pieces", found)
        pieces = part.get("pieces", [])
        bad = [line for piece in pieces for line in _fields(piece, catalog.PIECE_FIELDS, f"a piece in {path.name}")]
        found += bad
        if bad or not part:
            continue
        total += len(pieces)
        if part.get("key") != key:
            found.append(f"{path.name} says it is {part.get('key')}")
        if issue["kind"] not in KINDS:
            found.append(f"{key} has the kind {issue['kind']}")
        if not 0 < len(pieces) <= catalog.ISSUE_PIECES:
            found.append(f"{path.name} has {len(pieces)} pieces")
        if issue["pieces"] != len(pieces):
            found.append(f"index.json says {key} has {issue['pieces']} pieces, {path.name} has {len(pieces)}")
        if issue["lead"] not in [piece["title"] for piece in pieces[:1]]:
            found.append(f"the lead of {key} is not its first piece")
        orders = [piece["order"] for piece in pieces]
        if len(set(orders)) < len(orders) or orders != sorted(orders, reverse=issue["kind"] == "notes"):
            found.append(f"the pieces of {key} are not in order")
        folder = source if key == "all" else source / key
        for piece in pieces:
            path = folder / piece["file"]
            listed.add(path)
            found += [f"{key}, {path.name}: {line}" for line in _piece(path, piece, issue["kind"], faces)]
    numbers = [int(issue["key"]) for issue in issues if isinstance(issue, dict) and issue.get("kind") == "issue"
               and str(issue.get("key")).isdigit()]
    if numbers != sorted(numbers, reverse=True):
        found.append("the issues are not listed from the newest")
    if total > catalog.PIECES:
        found.append(f"{source.name} has {total} pieces, more than {catalog.PIECES}")
    books, catalogs = in_order(source)  # Only what `load` would copy matters.
    extra = [path for path in books + catalogs if path not in listed]
    return [f"{source.name}: {line}" for line in found + [f"{path.name} is in no catalog" for path in extra]]


def _piece(path: Path, piece: dict, kind: str, faces: opener.Faces) -> list[str]:
    found = []
    name = piece["file"]
    if not re.fullmatch(r"[A-Za-z0-9 ]+\.epub", name) or len(name) > NAME_LIMIT:
        found.append("the file name is not only letters, digits and spaces, or is too long")
    if not name.startswith(f"{piece['order']:02d} "):
        found.append("the file name doesn't start with its order")
    if piece["shelf"] not in ("new", "back"):
        found.append(f"the shelf is {piece['shelf']}")
    lines = piece["title_stack"]
    if not lines or not all(isinstance(line, list) and len(line) == 2 and isinstance(line[0], str) and
                            type(line[1]) is int and 6 <= line[1] <= 34 for line in lines):
        found.append("the title stack is not a list of words and sizes")
    elif " ".join(line[0] for line in lines).split() != piece["title"].split():
        found.append("the title stack doesn't spell the title")
    for key in ("published", "added"):
        try:
            date.fromisoformat(piece[key] or "2000-01-01")
        except ValueError:
            found.append(f"{key} is not a date: {piece[key]}")
    if not piece["published"]:
        found.append("it has no date of publication")
    try:
        return found + _epub(path, piece, kind, faces)
    except Exception as error:
        return found + [f"the EPUB can't be read: {error!r}"]


def _epub(path: Path, piece: dict, kind: str, faces: opener.Faces) -> list[str]:
    """The EPUB's structure, styles, links, pictures and words. KeyError means a file is missing in it."""
    found = []
    with zipfile.ZipFile(path) as book:
        if book.testzip():
            found.append("the EPUB is damaged")
        first = book.infolist()[0]
        if first.filename != "mimetype" or first.compress_type or book.read(first) != b"application/epub+zip":
            found.append("the first file in the EPUB is not its type")
        parts = {name: book.read(name) for name in book.namelist()}
    container = lxml.etree.fromstring(parts["META-INF/container.xml"])
    package = lxml.etree.fromstring(parts[container.xpath("string(//*[local-name()='rootfile']/@full-path)")])
    items = {item.get("id"): item for item in package.iter("{*}item")}
    names = [item.get("href") for item in items.values()]
    for name in sorted({*names} ^ {*parts} - {"mimetype", "META-INF/container.xml", "content.opf"}):
        found.append(f"{name} is not both in the EPUB and on its list")
    found += [f"{item.get('href')} is said to be {item.get('media-type')}" for item in items.values()
              if item.get("media-type") != epub.TYPES.get(splitext(item.get("href"))[1])]
    if plain(next(package.iter("{*}title"))) != " ".join(piece["title"].split()):
        found.append("the EPUB has another title")
    pages = {(name := items[ref.get("idref")].get("href")): lxml.etree.fromstring(parts[name])
             for ref in package.iter("{*}itemref")}
    nav = next(item.get("href") for item in items.values() if item.get("properties") == "nav")
    contents = lxml.etree.fromstring(parts[nav])
    if [link.get("href") for link in contents.iter("{*}a") if "#" not in link.get("href")] != list(pages):
        found.append("the table of contents doesn't list the pages")
    found += _links({**pages, nav: contents}, parts)
    for name, data in parts.items():
        if name.endswith(".css"):
            found += [f"the firmware doesn't know {line}" for line in sheet.problems(data.decode())]
            found += [] if data.strip() else ["the style sheet is empty"]
        if name.endswith(".ttf"):
            found += [f"{name}: {line}" for line in _font(data)]
        if splitext(name)[1] in FORMATS:
            found += [f"{name}: {line}" for line in _picture(data, FORMATS[splitext(name)[1]])
                      if name != opener.LAMP_FILE]
    order = list(pages)
    if order[0] != "opener.xhtml" or not pages[order[0]].xpath("//*[@class='opener']"):
        found.append("the first page is not the opener")
    elif (foot := opener.foot(pages[order[0]], faces)) > opener.FOOT:
        found.append(f"the opener is {foot - opener.FOOT} pixels too tall for one page")
    if kind == "lessons":
        words = sum(words_in(page) for name, page in list(pages.items())[1:] if name != "sources.xhtml")
        found += _lesson(pages)
    else:
        words = words_in(pages["text.xhtml"])
        last = plain(pages[order[-1]])
        address = package.xpath("string(//*[local-name()='source'])")
        year = piece["published"][:4]
        whole = "".join(pages[order[-1]].itertext())  # The address can take more than one line.
        if piece["author"] not in last or not address or address not in whole or year not in last:
            found.append("the last page doesn't name the author, date and address")
    if not within(words, piece["words"]):
        found.append(f"the EPUB has {words} words, the catalog says {piece['words']}")
    return found


def _links(pages: dict, parts: dict) -> list[str]:
    found = []
    every = [(name, node.get("id")) for name, page in pages.items() for node in page.iter() if node.get("id")]
    ids = {*every}
    found += [f"{name} has the id {given} twice" for name, given in sorted(ids) if every.count((name, given)) > 1]
    for name, page in pages.items():
        for node in page.iter("{*}a", "{*}img", "{*}link"):
            target, _, anchor = unquote(node.get("href") or node.get("src") or "").partition("#")
            target = target or name
            if target not in parts or anchor and (target, anchor) not in ids:
                found.append(f"{name} points to {target}#{anchor}, which is not there")
        for node in page.iter():
            if tag(node) in ("svg", "iframe", "video", "audio", "script", "object"):
                found.append(f"{name} has a {tag(node)}, which the reader can't show")
            if node.get("style"):
                found += [f"the firmware doesn't know {line}" for line in sheet.problems(f"p {{{node.get('style')}}}")]
    return found


def _picture(data: bytes, expected: str) -> list[str]:
    found = []
    try:
        picture = Image.open(io.BytesIO(data))
        picture.load()
    except Exception:
        return ["the picture can't be read"]
    if picture.format != expected:
        found.append(f"is really a {picture.format}")
    if picture.mode not in ("1", "L"):
        found.append(f"is not gray but {picture.mode}")
    if picture.width != sheet.WIDTH or picture.height > sheet.PICTURE_HEIGHT:
        found.append(f"is {picture.width}x{picture.height}, not {sheet.WIDTH} wide and at most {sheet.PICTURE_HEIGHT}")
    if picture.info.get("progressive"):
        found.append("is a progressive JPEG, which the reader shows blurred")
    return found


def _lesson(pages: dict) -> list[str]:
    names = [f"{page_name(name)}.xhtml" for name in SECTIONS]
    if list(pages)[1:] not in (names, [*names, "sources.xhtml"]):
        return ["the lesson's pages are not " + ", ".join(SECTIONS)]
    words = count(plain(pages["idea.xhtml"].find(".//{*}body"))) - 1  # Without the heading.
    return [f"the idea has {words} words, more than {IDEA_WORDS}"] if words > IDEA_WORDS else []


def _report(card: Path) -> list[str]:
    """Built articles against the word counts of the site's pages."""
    path = card / REPORT
    if not path.exists():
        return []
    try:
        entries = [entry for entry in json.loads(path.read_bytes())["articles"] if entry["status"] == "built"]
        return [f"{entry['title']}: {entry['epub_words']} words, the page has {entry['page_words']}"
                for entry in entries if not within(entry["epub_words"], entry["page_words"])]
    except Exception as error:
        return [f"{REPORT} can't be read: {error!r}"]
