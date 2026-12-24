"""What the test cases of press share: a card with fonts, and a magazine to build it from."""

import json
import shutil
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

import press_fixture as fixture
from press import archive, check, fetch, magazine

EXAMPLE = ROOT / "tools" / "press" / "examples" / "why-ice-floats.md"
BRIDGE = "the-price-of-a-bridge"
BIO = "Ada Quill is a clerk who lives by the river."


class Folder(unittest.TestCase):
    """A temporary folder with a card that has fonts."""

    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.folder)
        self.card = self.folder / "card"
        fixture.fonts(self.card)

    def serve(self, pages: dict) -> fixture.Server:
        server = fixture.Server(pages)
        self.addCleanup(server.close)
        return server

    def fetcher(self, server: fixture.Server, pause: float = 0) -> fetch.Fetcher:
        return fetch.Fetcher(self.folder / "cache", server.url, pause)

    def lesson(self, change=lambda text: text) -> Path:
        path = self.folder / "lesson.md"
        path.write_text(change(EXAMPLE.read_text()))
        return path


class Press(Folder):
    """The whole way, from the site to a card."""

    def setUp(self):
        super().setUp()
        self.pages_of = fixture.Magazine()
        self.server = self.serve(self.pages_of.pages)
        patch = mock.patch.object(magazine, "SITE", self.server.url)
        patch.start()
        self.addCleanup(patch.stop)

    def run_press(self, fresh: bool = False) -> archive.Archive:
        work = archive.Archive(self.card, self.fetcher(self.server), self.folder / "redraws", say=lambda text: None)
        work.run(fresh)
        return work

    def report(self) -> dict:
        report = json.loads((self.card / archive.REPORT).read_text())
        return {entry["url"].rstrip("/").rpartition("/")[2]: entry for entry in report["articles"]}

    def problems(self) -> list[dict]:
        return json.loads((self.card / archive.REPORT).read_text())["lists_with_problems"]

    def catalog(self, name: str) -> dict:
        return json.loads((self.card / magazine.NAME / ".catalog" / f"{name}.json").read_text())

    def only(self, markup: str, bio: str = BIO, standfirst: str = fixture.BRIDGE[3], change=lambda page: page,
             day: str = "2026-03-05") -> dict:
        """Build a magazine of one article with this body. Returns its entry in the report."""
        kept = ("/robots.txt", "/uploads/")
        for path in [path for path in self.pages_of.pages if not path.startswith(kept)]:
            del self.pages_of.pages[path]
        piece = (*fixture.BRIDGE[:3], standfirst, "History")
        page = fixture.article(piece[1], piece[2], standfirst, markup, bio, day)
        self.pages_of.add(piece, change(page))
        self.pages_of.pages["/archive/"] = self.pages_of.index(["/issue-26/"])
        self.pages_of.pages["/issue-26/"] = self.pages_of.collection([piece])
        self.run_press()
        entry = self.report()[BRIDGE]
        if entry["status"] == "built":
            self.assertEqual(check.check(self.card), [])
        return entry

    def book(self, slug: str = BRIDGE) -> dict[str, bytes]:
        """The files in an article's EPUB."""
        with zipfile.ZipFile(self.card / self.report()[slug]["file"]) as book:
            return {name: book.read(name) for name in book.namelist()}

    def text(self, page: str = "text") -> str:
        return self.book()[f"{page}.xhtml"].decode()
