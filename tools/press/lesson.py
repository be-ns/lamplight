"""Lessons: a Markdown file with five sections becomes a short EPUB."""

from dataclasses import dataclass
from datetime import date
from html import escape
from pathlib import Path
from urllib.parse import unquote, urlsplit

import lxml.etree
import lxml.html
import markdown

from . import catalog, epub, files, opener
from .archive import display_font
from .body import Body, words_in
from .fetch import Missing
from .pictures import Pictures
from .words import count, file_name, length, plain, tag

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
    html = markdown.markdown(path.read_text("utf-8"), extensions=["tables", "sane_lists", "smarty"],
                             output_format="xhtml")
    root = lxml.html.fragment_fromstring(html, create_parent="div")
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
    return Path(unquote(parts.path)).read_bytes()


def build(path: Path, card: Path) -> Path:
    """Build a lesson and add it to the catalog. The same title replaces the earlier version."""
    lesson = read(path)
    source, fonts = card / SOURCE, card / ".fonts"
    known = files.read_json(source / ".catalog" / "all.json") or {"pieces": []}
    others = [piece for piece in known["pieces"] if piece["title"] != lesson.title]
    earlier = next((piece for piece in known["pieces"] if piece["title"] == lesson.title), None)
    if len(others) >= catalog.ISSUE_PIECES:
        raise ValueError(f"{SOURCE} already holds {catalog.ISSUE_PIECES} lessons, the most a catalog can list")

    pictures = Pictures(beside, path.stem, fonts, path.parent / "redraws")
    pages, words = [], 0
    for name, section in lesson.sections.items():
        body = Body(section, path.resolve().as_uri(), pictures, drop_cap=False)
        markup = f"<h2>{escape(name)}</h2>\n{body.markup}"
        words += words_in(lxml.etree.fromstring(epub.XHTML.format(title="", body=markup).encode()))
        pages.append((name.lower().replace(" ", "-"), name, markup))
    if pictures.notes:
        raise ValueError("; ".join(pictures.notes))

    stack = opener.stack(lesson.title, opener.Face(display_font(fonts)), opener.room_for_title(lesson.standfirst, ""))
    front = opener.page(stack, lesson.standfirst, "", f"{length(words)} · Lesson")
    order = earlier["order"] if earlier else max((piece["order"] for piece in others), default=0) + 1
    day = earlier["added"] if earlier else date.today().isoformat()
    name = file_name(order, lesson.title)
    book = epub.Book(lesson.title, [], f"lesson:{lesson.title}", day, lesson.title,
                     [("opener", lesson.title, front), *pages], pictures.files)
    epub.write(source / name, book, display_font(fonts))
    piece = {"file": name, "order": order, "title": lesson.title, "title_stack": stack,
             "standfirst": lesson.standfirst, "author": "", "topic": "", "words": words, "published": day,
             "added": day, "shelf": "new"}
    pieces = sorted([*others, piece], key=lambda piece: piece["order"])
    catalog.write(source, [{"key": "all", "kind": "lessons", "label": "Lessons", "numeral": "", "pieces": pieces}])
    return source / name
