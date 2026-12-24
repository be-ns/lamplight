"""Proves the text of EPUBs: reads every page on the simulated reader, by day and at Night, and compares it with the file.

    LAMPSIM=<program> LAMPFONTS=<folder with .fonts> python3 test/lampsim/prove.py [options] EPUB_OR_FOLDER...

    --jobs N          books at the same time, 1 to 3 (default 2)
    --part I/N        only every Nth book, starting with the Ith, to split a long list over several runs
    --day-only        half the time: no second pass with Night on from the start
    --evidence DIR    keeps the pictures of pages with a problem. Don't commit those of real articles
    --report FILE     one JSON object a line for each problem and for each book

Exit code 1 when a rule is broken. The rules are in RULES below, from "Tests" in docs/lamplight/spec.md.
"""

import argparse
import bisect
import collections
import dataclasses
import functools
import json
import multiprocessing
import os
import pathlib
import posixpath
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.parse
import zipfile

import lxml.etree
from PIL import Image, ImageFont

from lampsim import write_settings

RULES = {
    "text": "no word is lost, repeated or out of order",
    "letters": "no box or question mark for a letter that the fonts don't have",
    "margin": "no ink outside x 21 to 459",
    "gap-small": "no word gap under 6 px at 15 pt",
    "gap-large": "at most 15 percent of the justified lines have a gap over 18 px",
    "hyphens": "never three hyphens in a row",
    "end-of-word": "no last line that is only the end of a word",
    "heading": "no heading at the bottom of a page",
    "lone-line": "no single line of a paragraph alone",
    "night": "day ink and night ink have the same line breaks",
}
LEFT, RIGHT = 21, 459
SMALL, LARGE, PART = 6, 18, 0.15
ENOUGH_LINES = 60  # a share of fewer justified lines says nothing
FOLIO = 745  # the page's own text is above it
CLOCK = 1_781_000_000
CHUNK = 250  # pages a run; a longer book goes on after a sleep
HEADINGS = {f"h{i}" for i in range(1, 7)}
BLOCKS = HEADINGS | set(
    "p li div br blockquote section article aside figure figcaption table tr td th caption ul ol dl "
    "dt dd pre hr header footer main nav address body hgroup details summary".split()
)
HIDDEN = {"head", "style", "script", "title", "rp", "rt"}
DROPPED = "\u00ad\u200b\u200c\u200d\u2060\ufeff"  # never drawn, and no letters
MARK = re.compile(r"[†‡*]|\d{1,3}")  # of a note
BACK = ("↩", "↩\ufe0e", "↑")  # the link from a note to its mark
HYPHEN = re.compile(r"\w-$")  # not a rule made of them
SPACES = re.compile(r"[\s\u00a0\u202f\u2002-\u200a]+")


@dataclasses.dataclass
class Block:
    """One paragraph of the file: letters without spaces, and before which of them a space stands."""

    tag: str
    note: bool = False
    marker: str = ""  # of a list item, which the reader adds
    row: int = 0  # of a table: its cells are drawn side by side
    marks: dict = dataclasses.field(default_factory=dict)  # links to notes: their first letter, and the one after them
    lines: int = 0  # lines the author broke by hand
    letters: list = dataclasses.field(default_factory=list)
    spaces: set = dataclasses.field(default_factory=set)
    pending: bool = False

    def add(self, text):
        for part in re.split(f"({SPACES.pattern})", text):
            if SPACES.fullmatch(part):
                self.pending = True
                continue
            for letter in part:
                if letter in DROPPED:
                    continue
                if self.pending and self.letters:
                    self.spaces.add(len(self.letters))
                self.pending = False
                self.letters.append(letter)


def tag_of(node):
    return lxml.etree.QName(node).localname.lower() if isinstance(node.tag, str) else ""


def blocks_of(data, hidden_classes=()):
    """The text of one part of a book, in the order of the file."""
    parser = lxml.etree.XMLParser(resolve_entities=False, recover=True, no_network=True)
    root = lxml.etree.fromstring(re.sub(rb"&nbsp;", b"&#160;", data), parser)
    found = [Block("body")]
    rows = [0, 0]  # how many there were, and the one we are in

    def new(tag, note, marker=""):
        if found[-1].letters or found[-1].marker:
            found.append(Block(tag, note))
        found[-1].row = rows[1]
        found[-1].tag, found[-1].note, found[-1].marker = tag, note, marker or found[-1].marker

    def walk(node, tag, note, lists):
        name = tag_of(node)
        if name in HIDDEN or node.get("hidden") is not None or "display: none" in (node.get("style") or ""):
            return
        if set((node.get("class") or "").split()) & set(hidden_classes):
            return
        kind = node.get("{http://www.idpf.org/2007/ops}type") or ""
        note = note or (name == "aside" and "note" in kind)
        if name == "br":
            found[-1].lines += 1
            found[-1].pending = True
            return
        if name in BLOCKS:
            inner = name if name in HEADINGS or name in ("p", "li", "td", "th", "figcaption") else tag
            inner = tag if tag in HEADINGS or (tag in ("li", "td", "th") and name == "p") else inner
            marker = ""
            if name in ("ul", "ol"):
                plain = "none" in (node.get("style") or "") or "counted" in (node.get("class") or "")
                lists = [*lists, [name, 0, plain]]
            if name == "li" and lists:
                lists[-1][1] += 1
                marker = "" if lists[-1][2] else "\u2022" if lists[-1][0] == "ul" else f"{lists[-1][1]}."
            if name == "tr":
                rows[:] = rows[0] + 1, rows[0] + 1
            new(inner, note, marker)
            tag = inner
        start, block = len(found[-1].letters), found[-1]
        if node.text:
            found[-1].add(node.text)
        for child in node:
            if isinstance(child.tag, str):
                walk(child, tag, note, lists)
            elif isinstance(child, lxml.etree._Entity):
                found[-1].add(child.text)
            if child.tail:
                found[-1].add(child.tail)
        if kind == "noteref" and found[-1] is block and len(block.letters) > start:
            block.marks[start] = len(block.letters)
        if name in BLOCKS:
            if name == "tr":
                rows[1] = 0
            new(tag, note)

    body = next((node for node in root.iter() if tag_of(node) == "body"), None)
    if body is not None:
        walk(body, "p", False, [])
    return [block for block in found if block.letters]


def read_book(path):
    """The blocks of each part in reading order, and how many pictures there are."""
    with zipfile.ZipFile(path) as book:
        rootfile = lxml.etree.fromstring(book.read("META-INF/container.xml")).find(".//{*}rootfile").get("full-path")
        package = lxml.etree.fromstring(book.read(rootfile))
        files = {item.get("id"): item.get("href") for item in package.iter("{*}item")}
        blocks, pictures = [], 0
        for item in package.iter("{*}itemref"):
            name = posixpath.normpath(posixpath.join(posixpath.dirname(rootfile), files[item.get("idref")]))
            data = book.read(urllib.parse.unquote(name))
            pictures += data.count(b"<img") + data.count(b"<image")
            part = blocks_of(data)
            for block in part:
                block.row = (name, block.row) if block.row else 0
            if part:
                part[-1].last = True
            blocks += part
    return blocks, pictures


class Simulator:
    """One book on a card of its own, read to its end."""

    def __init__(self, path, folder):
        self.card, self.out = folder / "card", folder / "out"
        (self.card / "Books").mkdir(parents=True)
        os.symlink(pathlib.Path(os.environ["LAMPFONTS"]).resolve() / ".fonts", self.card / ".fonts")
        shutil.copyfile(path, self.card / "Books/book.epub")
        write_settings(self.card)

    def run(self, script, *options):
        file = self.out.parent / "script.lamp"
        file.write_text(script)
        command = [os.environ["LAMPSIM"], "--card", self.card, "--script", file, "--out", self.out]
        done = subprocess.run([*command, "--first-boot-time", str(CLOCK), *options], capture_output=True, text=True)
        if done.returncode:
            raise RuntimeError(f"lampsim ended with {done.returncode}: {(done.stdout + done.stderr)[-600:]}")

    def pages(self, night, most):
        """The words of each page, and its picture, until the caller has enough."""
        shutil.rmtree(self.out, ignore_errors=True)
        start = (
            "idle\nwait 500\n" + ("home\nidle\nwait 1500\n" if night else "") + "tap 240 150\nidle\nwait 3000\nidle\n"
        )
        first = 0
        while first < most:
            last = min(first + CHUNK, most)
            looks = [f"text p{i}\nshot p{i}\nkey down\nidle\nwait 100\nidle\n" for i in range(first, last)]
            self.run(start + "".join(looks) + "sleep\n", *(["--continue"] if first else []))
            for i in range(first, last):
                text, picture = self.out / f"p{i}.text.jsonl", self.out / f"p{i}.png"
                yield [json.loads(line) for line in text.read_text().splitlines()], picture
                text.unlink()
                picture.unlink()
            start, first = "wake\nidle\nwait 2000\nidle\n", last


@functools.lru_cache
def face(style):
    name = ("Regular", "Bold", "Italic", "BoldItalic")[style & 3]
    file = pathlib.Path(os.environ["LAMPFONTS"]) / ".fonts/LamplightDay" / f"LamplightDay-{name}.ttf"
    return ImageFont.truetype(str(file), 1000)


@functools.lru_cache(maxsize=100_000)
def width(text, style):
    """In pixels at 15 pt."""
    return face(style).getlength(text) * 31.25 / 1000


@functools.lru_cache
def letters_of_the_font():
    from fontTools.ttLib import TTFont

    file = pathlib.Path(os.environ["LAMPFONTS"]) / ".fonts/LamplightDay/LamplightDay-Regular.ttf"
    with TTFont(file) as font:
        return frozenset(font.getBestCmap())


@dataclasses.dataclass
class Line:
    page: int
    baseline: int
    block: int
    first: int  # its first and last letter in the block
    last: int
    words: list
    hyphen: bool = False  # added at its end


SIMPLE = {ord(letter): None for letter in "- " + DROPPED}


def same(drawn, written):
    return drawn == written or drawn.casefold() == written.casefold() or drawn.upper() == written.upper()


class Proof:
    """Follows the drawn words through the file."""

    SEEN = 14  # so many equal letters mean that the place is found again

    def __init__(self, blocks):
        self.blocks = blocks
        self.stream = [(b, i, letter) for b, block in enumerate(blocks) for i, letter in enumerate(block.letters)]
        # To find a place again, without the hyphens: the reader adds some.
        self.places = [at for at, (_, _, letter) in enumerate(self.stream) if letter != "-"]
        self.plain = "".join(self.simple(self.stream[at][2]) for at in self.places)
        self.row = None  # of a table, while its cells are read
        self.notes = {b: 0 for b, block in enumerate(blocks) if block.note}  # letters read of each
        self.unseen = []  # pictures that show only their description
        self.at = 0
        self.problems = []
        self.lines = []

    @staticmethod
    def simple(letter):
        small = letter.casefold()
        return small if len(small) == 1 else letter

    def done(self):
        self.pass_notes()
        return self.at >= len(self.stream)

    def problem(self, page, rule, detail):
        self.problems.append({"page": page, "rule": rule, "detail": detail})

    def page(self, number, words):
        """Follows the words of one page. False when the book ended before it."""
        words = [word for word in words if word["baseline"] < FOLIO and word["text"].strip()]
        places = {}  # of each word: its block, and its first and last letter there
        added = set()  # words with a hyphen that isn't in the file
        read = set()  # words of a note read at the foot of the page before the text above it
        description = False
        i = 0
        while i < len(words):
            if i in read:
                i += 1
                continue
            text = words[i]["text"]
            for letter in "\u2060\ufeff\u200b\u00ad":
                if letter in text:
                    self.problem(number, "letters", f"U+{ord(letter):04X} is drawn in {text[:24]!r}")
            letters = [letter for letter in text if letter not in DROPPED and not letter.isspace()]
            if text == "[Image:" and not self.expects(letters):
                description = True
                self.unseen.append(number)
            if description:
                description = not text.endswith("]")
                i += 1
                continue
            if self.done() and not self.note_at(words, i):
                return False  # the screens after the book
            if self.note_at(words, i) and not self.expects(letters):
                i = self.note(words, i, places, added)
                continue
            block, offset, _ = self.stream[self.at]
            marker = self.blocks[block].marker
            if marker and offset == 0 and "".join(letters) == marker and not self.expects(letters):
                i += 1
                continue
            mark = self.blocks[block].marks.get(offset)
            if mark and MARK.fullmatch(text.strip()) and not self.expects(letters):
                self.at += mark - offset
                i += 1
                continue
            if self.blocks[block].row:
                place = self.cell(words[i], letters)
            else:
                place = self.expects(letters)
                self.at += place[2] - place[1] + 1 if place else 0
            if place:
                places[i] = place
                if block in self.notes:
                    self.notes[block] = place[2] + 1
                if place[2] - place[1] + 1 < len(letters):
                    added.add(i)
                i += 1
            elif self.foot_note(words, i, places, added, read):
                continue  # the note is read; this word is tried again
            else:
                i = self.again(number, words, i)
        self.keep_lines(number, words, places, added)
        return True

    def pass_notes(self):
        """A note that was read below its mark isn't in the text a second time."""
        while self.at < len(self.stream):
            block, offset, _ = self.stream[self.at]
            if self.blocks[block].note and offset == 0 and self.notes[block] == len(self.blocks[block].letters):
                self.at += len(self.blocks[block].letters)
            else:
                break

    def note_at(self, words, i):
        """The note that goes on, or starts, with this word at the foot of a page."""
        if not self.notes:
            return None
        if MARK.fullmatch(words[i]["text"].strip()) and i + 1 < len(words):
            i += 1  # its own mark
        page = "".join(word["text"] for word in words[i : i + self.SEEN]).translate(SIMPLE)
        for block, offset in self.notes.items():
            written = "".join(self.blocks[block].letters[offset : offset + 2 * self.SEEN]).translate(SIMPLE)
            size = min(len(page), len(written), self.SEEN)
            if size and page[:size] == written[:size]:
                return block
        return None

    def note(self, words, i, places, added):
        block = self.note_at(words, i)
        if self.notes[block] == 0 and not self.fits(list(words[i]["text"]), block, 0):
            i += 1  # its own mark
        while i < len(words):
            letters = [letter for letter in words[i]["text"] if letter not in DROPPED and not letter.isspace()]
            place = self.fits(letters, block, self.notes[block])
            if not place:
                break
            places[i] = place
            if place[2] - place[1] + 1 < len(letters):
                added.add(i)
            self.notes[block] = place[2] + 1
            i += 1
        if "".join(self.blocks[block].letters[self.notes[block] :]) in BACK:
            self.notes[block] = len(self.blocks[block].letters)
        return i

    def foot_note(self, words, i, places, added, read):
        """A note drawn at the foot, below text that comes after its mark: read it now, if its mark is above."""
        for j in range(i + 1, len(words)):
            block = self.note_at(words, j)
            if block is None or j in read or self.notes[block] >= len(self.blocks[block].letters):
                continue
            mark = words[j]["text"].strip()
            if not MARK.fullmatch(mark) or mark not in {word["text"].strip() for word in words[:j]}:
                continue  # a note is drawn with its mark, and the mark is on this page above it
            end = self.note(words, j, places, added)
            if end == j:
                continue
            read.update(range(j, end))
            self.pass_notes()
            return True
        return False

    def fits(self, letters, block, offset):
        """Where these letters stand in the block, if they are what comes next. One hyphen can be added at the end."""
        written = self.blocks[block].letters[offset : offset + len(letters)]
        count = 0
        while count < len(written) and same(letters[count], written[count]):
            count += 1
        if count == len(letters) or (count and count == len(letters) - 1 and letters[-1] == "-"):
            return [block, offset, offset + count - 1]
        return None

    def expects(self, letters):
        return None if self.done() else self.fits(letters, *self.stream[self.at][:2])

    def cell(self, word, letters):
        """The same for a row of a table, where a word can belong to each of the cells."""
        first = self.stream[self.at][0]
        if self.row is None:
            cells = [b for b in range(first, len(self.blocks)) if self.blocks[b].row == self.blocks[first].row]
            self.row = {b: [0, None] for b in cells}
        open_cells = [b for b, (offset, _) in self.row.items() if offset < len(self.blocks[b].letters)]
        fitting = [place for place in (self.fits(letters, b, self.row[b][0]) for b in open_cells) if place]
        if not fitting:
            return None
        near = lambda place: abs(word["x"] - (self.row[place[0]][1] or word["x"]))  # noqa: E731
        block, start, end = place = min(fitting, key=near)
        self.row[block] = [end + 1, word["x"]]
        if all(offset == len(self.blocks[b].letters) for b, (offset, _) in self.row.items()):
            self.at += sum(len(self.blocks[b].letters) for b in self.row)
            self.row = None
        return place

    def again(self, number, words, i):
        """After a difference: the nearest word from which page and file agree again."""
        self.row = None
        page = [("".join(map(self.simple, word["text"])).translate(SIMPLE), k) for k, word in enumerate(words[i:], i)]
        now = bisect.bisect_left(self.places, self.at)
        for skip in range(len(page)):
            piece = "".join(text for text, _ in page[skip:])[: self.SEEN]
            found = self.plain.find(piece, now, now + 6000) if len(piece) >= 6 else -1
            if found >= 0:
                break
        else:
            piece = "".join(text for text, _ in page)
            twice = len(piece) >= 6 and piece[: self.SEEN] in self.plain[:now]
            what = "is on the reader for a second time" if twice else "isn't in the file here"
            self.problem(number, "text", f"{piece[:30]!r} {what}")
            return len(words)
        lost, extra = self.plain[now:found], "".join(text for text, _ in page[:skip])
        if lost:
            self.problem(number, "text", f"lost: {lost[:30]!r}, {len(lost)} letters")
        if extra:
            self.problem(number, "text", f"not in the file here: {extra[:30]!r}, {len(extra)} letters")
        if not lost and not extra:  # only hyphens differ
            self.problem(number, "text", f"another hyphen at {piece!r}")
            found += len(page[0][0])
            skip = 1
        self.at = self.places[found] if found < len(self.places) else len(self.stream)
        return i + skip

    def keep_lines(self, number, words, places, added):
        rows = collections.OrderedDict()
        for index, word in enumerate(words):
            if index in places and "scale" not in word:  # a drop cap stands beside several lines
                block, first, last = places[index]
                rows.setdefault((block, word["baseline"]), []).append((index, first, last))
        for (block, baseline), row in rows.items():
            line = Line(number, baseline, block, row[0][1], row[-1][2], [words[index] for index, _, _ in row])
            line.starts = [first for _, first, _ in row]
            line.hyphen = row[-1][0] in added
            self.lines.append(line)

    def check_lines(self):
        """The rules for lines and pages, once every page was read."""
        body = collections.Counter(word["font"] for line in self.lines for word in line.words).most_common(1)
        body = body[0][0] if body else None
        by_block = collections.defaultdict(list)
        for line in self.lines:
            by_block[line.block].append(line)
        justified = wide = 0
        for number, lines in by_block.items():
            block = self.blocks[number]
            for a, b, c in zip(lines, lines[1:], lines[2:]):
                if all(HYPHEN.search(line.words[-1]["text"]) for line in (a, b, c)):
                    self.problem(c.page, "hyphens", f"three lines in a row end with one, at y {c.baseline}")
            if (
                len(lines) > 1
                and lines[-2].hyphen
                and not any(lines[-1].first < i <= lines[-1].last for i in block.spaces)
            ):
                self.problem(
                    lines[-1].page, "end-of-word", f"at y {lines[-1].baseline}: {lines[-1].words[0]['text'][:12]!r}"
                )
            if block.lines or block.tag in ("td", "th"):
                continue  # verse and tables
            pages = [line.page for line in lines]
            if block.tag not in HEADINGS and len(lines) > 1 and pages[0] != pages[-1]:
                if pages.count(pages[0]) == 1:
                    self.problem(pages[0], "lone-line", f"the first line of a paragraph of {len(lines)}")
                if pages.count(pages[-1]) == 1:
                    self.problem(pages[-1], "lone-line", f"the last line of a paragraph of {len(lines)}")
            for line in lines:
                if any(word["font"] != body or "scale" in word for word in line.words) or block.tag in HEADINGS:
                    continue
                gaps = self.gaps(block, line)
                if not gaps:
                    continue
                if min(gaps) < SMALL:
                    self.problem(line.page, "gap-small", f"{min(gaps)} px at y {line.baseline}")
                end = line.words[-1]
                if line is not lines[-1] and end["x"] + width(end["text"], end["style"]) > RIGHT - 10:
                    justified += 1
                    wide += max(gaps) > LARGE
        last = {}
        for line in self.lines:
            if line.page not in last or line.baseline >= last[line.page].baseline:
                last[line.page] = line
        for page, line in last.items():
            block = self.blocks[line.block]
            if block.tag in HEADINGS and not getattr(block, "last", False) and line is by_block[line.block][-1]:
                if line.baseline > 470:  # a page of its own ends early
                    self.problem(page, "heading", f"at y {line.baseline}")
        share = wide / justified if justified else 0
        if justified >= ENOUGH_LINES and share > PART:
            self.problem(0, "gap-large", f"{share:.0%} of {justified} justified lines")
        return justified, wide

    def gaps(self, block, line):
        """In whole pixels, because words start at whole pixels."""
        found = []
        for (one, two), start in zip(zip(line.words, line.words[1:]), line.starts[1:]):
            if start in block.spaces:
                found.append(round(two["x"] - one["x"] - width(one["text"], one["style"])))
        return found


def outside(picture):
    """Ink beside the page's frame."""
    with Image.open(picture) as image:
        ink = image.convert("L").point(lambda value: 255 if value < 250 else 0)
        return [
            name
            for name, box in (("left", (0, 0, LEFT, 800)), ("right", (RIGHT + 1, 0, 480, 800)))
            if ink.crop(box).getbbox()
        ]


def prove(path, day_only=False, evidence=None):
    """Reads a book and gives its problems and a line of numbers."""
    path = pathlib.Path(path)
    blocks, pictures = read_book(path)
    letters = sum(len(block.letters) for block in blocks)
    most = letters // 250 + 3 * pictures + len(blocks) // 4 + 60
    proof = Proof(blocks)
    lines = {}
    boxes = set()  # letters the reader drew as the font's box for unknown characters
    with tempfile.TemporaryDirectory(prefix="prove") as folder:
        simulator = Simulator(path, pathlib.Path(folder))
        for night in (False, True)[: 1 if day_only else 2]:
            count = 0
            for number, (words, picture) in enumerate(simulator.pages(night, most), 1):
                places = [(word["x"], word["baseline"], word["text"]) for word in words if word["baseline"] < FOLIO]
                boxes.update(letter for word in words for letter in word.get("boxes", ""))
                if not night:
                    if proof.done() or not proof.page(number, words):
                        break
                    lines[number] = places
                elif number > len(lines):
                    break
                elif places != lines[number]:
                    proof.problem(number, "night", difference(lines[number], places))
                count = number
                for side in outside(picture):
                    proof.problem(number, "margin", f"{'Night' if night else 'day'}, on the {side}")
                if evidence:
                    shutil.copyfile(picture, pathlib.Path(folder) / f"{number:03d}-{'night' if night else 'day'}.png")
            if not night and not proof.done():
                proof.problem(count, "text", f"{len(proof.stream) - proof.at} letters at the end were not found")
            if night and count < len(lines):
                proof.problem(count, "night", f"{count} pages at Night, {len(lines)} by day")
        justified, wide = proof.check_lines()
        if evidence:
            for number in {problem["page"] for problem in proof.problems}:
                for picture in pathlib.Path(folder).glob(f"{number:03d}-*.png"):
                    shutil.copyfile(picture, pathlib.Path(evidence) / f"{path.stem[:40]}-{picture.name}")
    missing = sorted(
        {letter for block in blocks for letter in block.letters if ord(letter) not in letters_of_the_font()}
    )
    if missing:
        proof.problem(0, "letters", "not in the font: " + " ".join(f"U+{ord(letter):04X}" for letter in missing[:12]))
    numbers = {
        "pages": len(lines),
        "descriptions": len(proof.unseen),
        "letters": letters,
        "justified": justified,
        "wide": wide,
        # Not a rule. "letters" asks the font file, and so can't know what the reader wrote in a letter's place.
        "boxes": " ".join(f"U+{ord(letter):04X}" for letter in sorted(boxes)),
    }
    return {"book": path.stem, **numbers, "problems": sorted(proof.problems, key=lambda one: one["page"])}


def difference(day, night):
    for one, two in zip(day, night):
        if one != two:
            return f"{one[2][:16]!r} at {one[:2]} by day, {two[2][:16]!r} at {two[:2]} at Night"
    return f"{len(day)} words by day, {len(night)} at Night"


def work(job):
    path, day_only, evidence = job
    try:
        return prove(path, day_only, evidence)
    except Exception as error:  # one bad book must not end the run
        return {"book": pathlib.Path(path).stem, "error": f"{type(error).__name__}: {error}", "problems": []}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--jobs", type=int, default=2, choices=(1, 2, 3))
    parser.add_argument("--part", default="1/1")
    parser.add_argument("--day-only", action="store_true")
    parser.add_argument("--evidence")
    parser.add_argument("--report")
    parser.add_argument("books", nargs="+", type=pathlib.Path)
    options = parser.parse_args()
    if not os.environ.get("LAMPSIM") or not os.environ.get("LAMPFONTS"):
        sys.exit("Set LAMPSIM and LAMPFONTS, see test/lampsim/README.md")
    if options.evidence:
        os.makedirs(options.evidence, exist_ok=True)
    books = sorted(file for one in options.books for file in (one.rglob("*.epub") if one.is_dir() else [one]))
    part, parts = map(int, options.part.split("/"))
    jobs = [(book, options.day_only, options.evidence) for book in books[part - 1 :: parts]]
    total, broken, boxes = collections.Counter(), collections.Counter(), set()
    report = open(options.report, "w") if options.report else None
    with multiprocessing.Pool(options.jobs) as pool:
        for result in pool.imap_unordered(work, jobs):
            if report:
                print(json.dumps(result, ensure_ascii=False), file=report, flush=True)
            for key in ("pages", "letters", "justified", "wide"):
                total[key] += result.get(key, 0)
            boxes.update(result.get("boxes", "").split())
            rules = collections.Counter(problem["rule"] for problem in result["problems"])
            broken.update(rules)
            broken["error"] += "error" in result
            said = ", ".join(f"{rule} {count}" for rule, count in rules.items()) or result.get("error", "good")
            print(f"{result['book'][:60]}: {result.get('pages', 0)} pages, {said}", flush=True)
    print(
        f"\n{len(jobs)} books, {total['pages']} pages, {total['letters']} letters, "
        f"{total['wide']} of {total['justified']} justified lines with a gap over {LARGE} px"
    )
    for rule, count in broken.items():
        if count:
            print(f"{rule}: {count}  ({RULES.get(rule, 'the book could not be read')})")
    if boxes:
        print(f"drawn as a box: {' '.join(sorted(boxes))}")
    sys.exit(1 if +broken else 0)


if __name__ == "__main__":
    main()
