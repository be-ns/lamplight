"""Lessons: a Markdown file with five sections becomes a short EPUB."""

import re
from collections.abc import Callable
from dataclasses import dataclass
from datetime import date
from html import escape
from pathlib import Path
from urllib.parse import unquote, urlsplit

import lxml.etree
import lxml.html
import markdown

from . import catalog, epub, files, opener
from .archive import sources
from .body import Body, words_in
from .fetch import Missing
from .pictures import Pictures, lacking
from .record import Record
from .words import count, file_name, length, plain, scrub, tag

SOURCE = "Lessons"
SECTIONS = ["Idea", "Example", "Question", "Answer", "What to keep"]
IDEA_WORDS = 90


@dataclass
class Lesson:
    title: str
    standfirst: str
    sections: dict  # Name to the element that holds the section.


def read(path: Path) -> Lesson:
    """Parse and check a lesson. Raises ValueError with what to change."""
    html = markdown.markdown(path.read_text("utf-8-sig"), output_format="xhtml",
                             extensions=["tables", "sane_lists", "smarty", "fenced_code"])
    root = scrub(lxml.html.fragment_fromstring(html, create_parent="div"))
    if re.search(r"\[\^[^]\s]+\]", plain(root, lambda node: tag(node) in ("code", "pre"))) or any(
            plain(link).startswith("^") for link in root.iter("a")):
        raise ValueError("a lesson has no footnotes: write [words](address), and the address goes on the last page")
    blocks = [block for block in root if tag(block)]
    if not blocks or tag(blocks[0]) != "h1" or not plain(blocks[0]):
        raise ValueError("a lesson starts with its title: # Title")
    lesson = Lesson(plain(blocks[0]), "", {})
    for block in blocks[1:]:
        if tag(block) == "h1":
            raise ValueError("a lesson has one title")
        if tag(block) == "h2":
            name = plain(block)
            if name in lesson.sections:
                raise ValueError(f"the section {name} is there twice")
            lesson.sections[name] = lxml.html.Element("div")
        elif lesson.sections:
            list(lesson.sections.values())[-1].append(block)
        elif lesson.standfirst or tag(block) != "p":
            raise ValueError("only one paragraph can stand between the title and the idea")
        else:
            lesson.standfirst = plain(block)
    if list(lesson.sections) != SECTIONS:
        raise ValueError("a lesson has these sections, in this order: " + ", ".join(SECTIONS))
    for name, section in lesson.sections.items():
        if not plain(section) and not section.xpath(".//img"):
            raise ValueError(f"the section {name} is empty")
    words = count(plain(lesson.sections["Idea"]))
    if words > IDEA_WORDS:
        raise ValueError(f"the idea has {words} words, at most {IDEA_WORDS} are allowed")
    return lesson


def beside(address: str) -> bytes:
    """A picture on this computer, named in the Markdown file by its relative path."""
    parts = urlsplit(address)
    if parts.scheme != "file":
        raise Missing("a lesson's pictures must be files beside it")
    path = Path(unquote(parts.path))
    try:
        return path.read_bytes()
    except OSError as error:
        raise Missing(f"{path.name} can't be read: {error.strerror}") from error


def recall(path: Path, faces: opener.Faces) -> dict:
    """A lesson's place in the catalog, read from its EPUB. Raises ValueError if it can't be."""
    facts, parts = epub.read(path)
    try:
        pages = {name: lxml.etree.fromstring(parts[f"{name}.xhtml"]) for name in ("opener", *map(page_name, SECTIONS))}
        day, order = date.fromisoformat(facts["date"]).isoformat(), int(path.name[:2])
    except (KeyError, ValueError, lxml.etree.XMLSyntaxError) as error:
        raise ValueError(f"{path.name} is not a lesson: {error}") from error
    line = " ".join(plain(p) for p in pages["opener"].iterfind(".//{*}p[@class='standfirst']"))
    return entry(path.name, order, facts["title"], line, sum(words_in(pages[page_name(name)]) for name in SECTIONS),
                 day, faces)


def entry(name: str, order: int, title: str, standfirst: str, words: int, day: str, faces: opener.Faces) -> dict:
    return {"file": name, "order": order, "title": title,
            "title_stack": opener.Opener(title, standfirst, "", faces).stack, "standfirst": standfirst,
            "author": "", "topic": "", "words": words, "published": day, "added": day, "shelf": "new"}


def page_name(section: str) -> str:
    return section.lower().replace(" ", "-")


def build(path: Path, card: Path, say: Callable[[str], None] = print) -> Path:
    """Build a lesson and add it to the catalog. The same title replaces the earlier version."""
    lesson = read(path)
    source, fonts = card / SOURCE, card / ".fonts"
    faces, record = opener.Faces(fonts), Record()
    known = files.read_json(source / ".catalog" / "all.json")
    pieces = known["pieces"] if known else [recall(book, faces) for book in files.in_order(source)[0]]
    others = [piece for piece in pieces if piece["title"] != lesson.title]
    earlier = next((piece for piece in pieces if piece["title"] == lesson.title), None)
    if len(others) >= catalog.ISSUE_PIECES:
        raise ValueError(f"{SOURCE} already holds {catalog.ISSUE_PIECES} lessons, the most a catalog can list")

    pictures = Pictures(beside, path.stem, fonts, path.parent / "redraws")
    pages, words, links = [], 0, {}
    for name, section in lesson.sections.items():
        body = Body(section, path.resolve().as_uri(), pictures, record, drop_cap=False)
        markup = f"<h2>{escape(name)}</h2>\n{body.markup}"
        document = lxml.etree.fromstring(epub.XHTML.format(title="", body=markup).encode())
        words += words_in(document)
        strange = lacking(plain(document), pictures.body_font)
        if strange:
            record.note(f"the reader's font doesn't have {strange}")
        links |= {address: text for text, address in body.sources if address not in links}
        pages.append((page_name(name), name, markup))
    if pictures.notes:
        raise ValueError("; ".join(pictures.notes))
    if links:
        pages.append(("sources", "Sources", sources([(text, address) for address, text in links.items()], faces)))
    for line in [f"left out: {line}" for line in record.left_out] + record.notes:
        say(line)

    order = earlier["order"] if earlier else max((piece["order"] for piece in others), default=0) + 1
    day = earlier["added"] if earlier else date.today().isoformat()
    piece = entry(file_name(order, lesson.title), order, lesson.title, lesson.standfirst, words, day, faces)
    written = date.fromisoformat(day)
    front, images = opener.Opener(lesson.title, lesson.standfirst, "", faces).page(
        SOURCE, (length(words), f"{written.day} {written:%B %Y}"))
    book = epub.Book(lesson.title, [], f"lesson:{lesson.title}", day, lesson.title, SOURCE,
                     [("opener", lesson.title, front), *pages], images | pictures.files)
    epub.write(source / piece["file"], book, fonts)
    pieces = sorted([*others, piece], key=lambda piece: piece["order"])
    catalog.write(source, [{"key": "all", "kind": "lessons", "label": "Lessons", "numeral": "", "pieces": pieces}])
    return source / piece["file"]
