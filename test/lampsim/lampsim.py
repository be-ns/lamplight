"""Runs scripts on the simulated reader (tools/simulator). Needs LAMPSIM=<path of the lampsim program>.

LAMPFONTS=<folder that holds .fonts> is the card with the Lamplight fonts, made by `press fonts`.
LAMPSIM_KEEP=<folder> keeps the screenshots and logs of each test there, for a look.
"""

import datetime
import json
import os
import pathlib
import re
import shutil
import signal
import struct
import subprocess
import tempfile
import unittest
import zipfile
import zlib

from PIL import Image

from card_image import card_image

LAMPSIM = os.environ.get("LAMPSIM")
FONTS = os.environ.get("LAMPFONTS")
KEEP = os.environ.get("LAMPSIM_KEEP")
STRICT = os.environ.get("LAMPSIM_STRICT")
REPOSITORY = pathlib.Path(__file__).resolve().parents[2]
CLOCK = 1_781_000_000  # 9 June 2026, 10:13
EVENING = 1_781_035_000  # the same day, 19:56
TODAY = datetime.date(2026, 6, 9)


def png(width, height, gray):
    """A gray picture; gray(x, y) gives 0 to 255."""
    rows = b"".join(b"\0" + bytes(gray(x, y) for x in range(width)) for y in range(height))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")


class Glass(list):
    """A screenshot: 800 rows of 480 bytes, 0 for black to 255 for white. `glass[y][x]` is one pixel."""

    def __init__(self, path):
        with Image.open(path) as picture:
            assert picture.mode == "L", "lampsim writes 8-bit gray"
            width, height = picture.size
            data = picture.tobytes()
        super().__init__(data[y * width : (y + 1) * width] for y in range(height))

    def black(self):
        return sum(row.count(0) for row in self)

    def tones(self):
        return set(b"".join(self))

    def box(self, left=0, top=0, right=480, bottom=800, darker_than=128):
        """The smallest box around the ink in a part of the screen, as (left, top, right, bottom), or None."""
        table = bytes(value < darker_than for value in range(256))
        rows = [(y, self[y][left:right].translate(table)) for y in range(top, bottom)]
        rows = [(y, row) for y, row in rows if 1 in row]
        if not rows:
            return None
        return (
            left + min(row.index(1) for _, row in rows),
            rows[0][0],
            left + max(row.rindex(1) for _, row in rows) + 1,
            rows[-1][0] + 1,
        )

    def runs(self, y, left=0, right=480):
        """The black runs in one row, as (from, to) with `to` after the last black pixel."""
        found, start = [], None
        row = self[y]
        for x in range(left, right + 1):
            dark = x < right and row[x] < 128
            if dark and start is None:
                start = x
            elif not dark and start is not None:
                found.append((start, x))
                start = None
        return found

    def column_runs(self, x, top=0, bottom=800):
        found, start = [], None
        for y in range(top, bottom + 1):
            dark = y < bottom and self[y][x] < 128
            if dark and start is None:
                start = y
            elif not dark and start is not None:
                found.append((start, y))
                start = None
        return found


def book(path, title, chapters, files=None, css="", author="Nobody", opener=False):
    """A small EPUB. chapters: HTML bodies. files: more files by name, listed in the manifest.

    opener: the first chapter is the opener of an article, named as `press` names it.
    """
    files = dict(files or {})
    kinds = {"png": "image/png", "css": "text/css", "jpg": "image/jpeg"}
    files["style.css"] = css.encode()
    names = [f"c{i}.xhtml" for i in range(len(chapters))]
    if opener:
        names[0] = "opener.xhtml"
    items = "".join(f'<item id="c{i}" href="{n}" media-type="application/xhtml+xml"/>' for i, n in enumerate(names))
    items += "".join(
        f'<item id="f{i}" href="{n}" media-type="{kinds[n.rsplit(".", 1)[1]]}"/>' for i, n in enumerate(files)
    )
    spine = "".join(f'<itemref idref="c{i}"/>' for i in range(len(names)))
    links = "".join(f'<li><a href="{n}">Chapter {i + 1}</a></li>' for i, n in enumerate(names))
    path = pathlib.Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as out:
        out.writestr(zipfile.ZipInfo("mimetype"), "application/epub+zip")
        out.writestr(
            "META-INF/container.xml",
            '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
            '<rootfiles><rootfile full-path="o/p.opf" media-type="application/oebps-package+xml"/></rootfiles></container>',
        )
        out.writestr(
            "o/p.opf",
            '<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="u">'
            f'<metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:identifier id="u">{title}</dc:identifier>'
            f"<dc:title>{title}</dc:title><dc:creator>{author}</dc:creator><dc:language>en</dc:language></metadata>"
            '<manifest><item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>'
            f"{items}</manifest><spine>{spine}</spine></package>",
        )
        out.writestr(
            "o/nav.xhtml",
            '<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><body>'
            f'<nav epub:type="toc"><ol>{links}</ol></nav></body></html>',
        )
        for name, data in files.items():
            out.writestr(f"o/{name}", data)
        for name, body in zip(names, chapters):
            out.writestr(
                f"o/{name}",
                '<?xml version="1.0" encoding="utf-8"?><html xmlns="http://www.w3.org/1999/xhtml" '
                f'xmlns:epub="http://www.idpf.org/2007/ops"><head><title>'
                f'{title}</title><link rel="stylesheet" type="text/css" href="style.css"/></head><body>{body}</body></html>',
            )


TITLES = """The price of a bridge|How to dig a canal through a city that never sleeps|Iron gates|The second lamp
Why towns forgot how to build stairs|Salt|A short history of the elevator|The men who measured the rain
What the harbor knew|Seeds that wait a hundred years|The invention of the night shift|Paper|How glass learned to bend
The clock in the kitchen|A road made of wood""".replace("\n", "|").split("|")
AUTHORS = ("Ada Quill", "Tom Rivet and Ada Quill", "Mara Lind", "Jon Vester")
TOPICS = ("Cities", "History", "Science", "Technology", "Trade")
STANDFIRSTS = ("Why a town paid for the same stones three times.", "It took forty years and one stubborn clerk.")
SENTENCES = (
    "The keeper trimmed the wick at dusk and again at midnight, and wrote both times in the book.",
    "Nobody had asked the river, which had opinions of its own about where the road should cross it.",
    "She counted the steps twice, because the first number had seemed too small for so tall a tower.",
    "By morning the frost had drawn ferns on every window of the station, and the train was late.",
    "A good lamp, he said, is one that you forget while you are reading by it.",
    "They measured the rain in brass cups, on eleven roofs, for thirty-one years.",
)


def prose(paragraphs, sentences=5, start=0):
    """Invented paragraphs, each different from the one before it."""
    count = len(SENTENCES)
    return "".join(
        "<p>" + " ".join(SENTENCES[(start + p + s * (1 + p % 3)) % count] for s in range(sentences)) + "</p>"
        for p in range(paragraphs)
    )


class Magazine:
    """An invented magazine with its catalog on a card, as `press` lays it out. Newest issue first.

    `issues` numbered issues of `pieces` articles, one special issue and one set of notes. The first article of
    the newest issue has an opener of its own; all others are two short chapters.
    """

    def __init__(self, card, issues=26, pieces=7, folder="Works in Progress"):
        self.folder = pathlib.Path(card) / folder
        self.keys = [f"{n:02d}" for n in range(issues, 0, -1)]
        self.pieces = {}
        index = []
        for at, key in enumerate([*self.keys, "special", "notes"]):
            number = int(key) if key.isdigit() else 0
            kind = "issue" if number else key
            year = 2020 + (number + 1) // 4 if number else 2025
            rows = []
            for i in range(pieces):
                title = TITLES[(at * 4 + i) % len(TITLES)]
                file = f"{i + 1:02d} {title}.epub"
                author = AUTHORS[(at + i) % len(AUTHORS)]
                rows.append(
                    {
                        "file": file,
                        "order": i + 1,
                        "title": title,
                        "standfirst": STANDFIRSTS[(at + i) % len(STANDFIRSTS)],
                        "author": author,
                        "topic": TOPICS[(at + i) % len(TOPICS)],
                        "words": 700 + 530 * ((at * 3 + i) % 9),
                        "published": f"{year}-0{1 + i % 9}-05",
                        "added": "2026-06-01",
                        "shelf": "new" if at == 0 else "back",
                    }
                )
                first = f"<h1>{title}</h1><p>{author}</p>"
                book(self.folder / key / file, title, [first, prose(12, start=i)], author=author, opener=True)
            self.pieces[key] = rows
            label = f"Issue {number}" if number else {"special": "Special issue", "notes": "Notes"}[key]
            index.append(
                {
                    "key": key,
                    "kind": kind,
                    "label": label,
                    "numeral": str(number or ""),
                    "pieces": pieces,
                    "year": year,
                    "lead": rows[0]["title"],
                }
            )
            self.write(key, {"version": 2, "key": key, "pieces": rows})
        self.write("index", {"version": 2, "issues": index})

    def write(self, name, content):
        path = self.folder / ".catalog" / f"{name}.json"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(content, ensure_ascii=False))

    def path(self, key, number):
        """Where the reader finds an article, counted from 1."""
        return f"/{self.folder.name}/{key}/{self.pieces[key][number - 1]['file']}"


def dated(path, days_ago):
    """Sets the date of a file, which is the day a book came onto the card."""
    when = CLOCK - days_ago * 86400
    os.utime(path, (when, when))


def known(finding):
    """For a test that fails because of an open finding, named by the number of its file in qa/findings.

    The run then counts it as an expected failure. Once the finding isn't open any more, or if the test passes, it
    is a test like the others. With LAMPSIM_STRICT=1 it always is.
    """
    files = list((REPOSITORY / "qa/findings").glob(f"{finding}-*.md"))
    still_open = any(re.search(r"^State: open", file.read_text(), re.M) for file in files)
    return unittest.expectedFailure if still_open and not STRICT else lambda test: test


# Parts of the spec that no firmware has yet. Take a part out of this list when it is merged: its tests are ready.
NOT_BUILT = set()


def waits_for(part):
    """For a test of a part that is still being built. It is expected to fail as long as the part is in NOT_BUILT."""
    return unittest.expectedFailure if part in NOT_BUILT and not STRICT else lambda test: test


class Result:
    def __init__(self, out):
        self.out = pathlib.Path(out)
        self.events = [json.loads(line) for line in (self.out / "events.jsonl").read_text().splitlines()]

    def shot(self, name):
        return Glass(self.out / f"{name}.png")

    def text(self, name):
        return [json.loads(line) for line in (self.out / f"{name}.text.jsonl").read_text().splitlines()]

    def pieces(self, name):
        """The text of a screen, with the letters of a label joined: labels are drawn one letter at a time."""
        found = []
        for word in self.text(name):
            before = found[-1] if found else None
            letter = len(word["text"]) == 1
            if letter and before and before["letters"] and same_row(before, word) and 0 < word["x"] - before["to"] < 40:
                before["text"] += word["text"]
                before["to"] = word["x"]
                continue
            found.append({**word, "letters": letter, "to": word["x"]})
        return found

    def said(self, name):
        """Everything a screen says, in the order it was drawn."""
        return " ".join(piece["text"] for piece in self.pieces(name))

    def light(self, before=None):
        """What the light was told last, before a shot or at the end: (hz, bits, cool, warm)."""
        last = None
        for event in self.events:
            if event["type"] == "shot" and event["name"] == before:
                break
            if event["type"] == "light":
                last = (event["hz"], event["bits"], event["cool"], event["warm"])
        return last

    def between(self, first, last, kind="refresh"):
        """Events of one type between two shots."""
        at = {e["name"]: i for i, e in enumerate(self.events) if e["type"] == "shot"}
        return [e for e in self.events[at[first] : at[last]] if e["type"] == kind]

    def file(self, path):
        """A file the firmware wrote to the card."""
        return (self.out / "card-changes" / path.lstrip("/")).read_bytes()

    def wrote(self, path):
        return (self.out / "card-changes" / path.lstrip("/")).is_file()

    def json(self, path):
        return json.loads(self.file(path))

    def lamplight(self, name):
        """One of Lamplight's own files: next, states, light, sources or pace."""
        return self.json(f".crosspoint/lamplight/{name}.json")


def write_settings(card, **values):
    """A settings file with these choices. Lamplight adds its own defaults at the first start.

    The question of the first start, about gray letters, counts as answered.
    """
    path = card / ".crosspoint" / "settings.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps({"grayAsked": 1, **values}))


def same_row(one, two):
    return all(one[key] == two[key] for key in ("baseline", "font", "style", "black"))


@unittest.skipUnless(LAMPSIM and FONTS, "set LAMPSIM and LAMPFONTS")
class ReaderCase(unittest.TestCase):
    """Each test has a card with the fonts and its own output folder."""

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.card = pathlib.Path(folder.name) / "card"
        self.out = pathlib.Path(folder.name) / "out"
        shutil.copytree(pathlib.Path(FONTS) / ".fonts", self.card / ".fonts")
        self.settings()
        if KEEP:
            self.addCleanup(self.keep)

    def keep(self):
        if not self.out.exists():  # a test that called setUp again has removed this folder by now, or never used it
            return
        to = pathlib.Path(KEEP) / self.id()
        shutil.rmtree(to, ignore_errors=True)
        shutil.copytree(self.out, to, ignore=shutil.ignore_patterns("card.img", "state.bin"))

    def settings(self, **values):
        write_settings(self.card, **values)

    def assertSameShot(self, first, second):
        # assertEqual would spend minutes on the difference.
        other = sum(a != b for one, two in zip(first, second) for a, b in zip(one, two))
        self.assertEqual(other, 0, "pixels that differ")

    def assertSamePage(self, first, second):
        """The same page of a book, without its folio rule and the star on it: they are drawn from a guess of the pages to come."""
        self.assertSameShot(first[:736], second[:736])
        self.assertSameShot(first[757:], second[757:])

    def card_image(self):
        """The card in the reader, to be changed between two runs. Use it in a `with`."""
        return card_image(self.out)

    def run_script(self, script, *options, clock=CLOCK, timeout=600):
        if "--continue" not in options:
            shutil.rmtree(self.out, ignore_errors=True)
        path = self.out.parent / "script.lamp"
        path.write_text(script)
        command = [LAMPSIM, "--card", self.card, "--script", path, "--out", self.out, "--first-boot-time", str(clock)]
        # In a group of its own, because each start of the firmware is a process of its own.
        lampsim = subprocess.Popen(
            [*command, *options], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, start_new_session=True
        )
        try:
            said, _ = lampsim.communicate(timeout=timeout)
        except subprocess.TimeoutExpired:
            os.killpg(lampsim.pid, signal.SIGKILL)
            lampsim.communicate()
            self.fail(f"the reader does nothing any more for {timeout} s")
        self.assertEqual(lampsim.returncode, 0, said[-3000:])
        result = Result(self.out)
        self.assertEqual([e for e in result.events if e["type"] in ("error", "firmware_deadlock")], [])
        return result


# Scripts. Without a book that was begun, the first cell of Home offers one: "Read it now".
OPEN_FIRST_BOOK = "idle\nwait 500\ntap 240 150\nidle\nwait 2000\n"
NEXT_PAGE = "drag 400 400 120 400 150\nidle\nwait 500\n"
