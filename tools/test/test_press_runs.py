"""Runs that meet a difficult site, a damaged card, a full disk or another run."""

import contextlib
import io
import json
import shutil
import subprocess
import unittest
import zipfile
from pathlib import Path
from unittest import mock

import lxml.etree

import press_fixture as fixture
from press_cases import EXAMPLE, Folder, Press
from press import __main__ as main
from press import archive, check, fetch, files, lesson, load, magazine, words

ROBOTS = ("text/plain", b"User-agent: *\nDisallow: /private/\n")


class Asking(Folder):
    def test_robots_as_different_editors_save_them(self):
        for text in (b"\xef\xbb\xbfUser-agent: *\nDisallow: /private/", b"User-agent: *\r\nDisallow: /private/\r\n",
                     b"User-Agent : *\nDisallow : /private/ # no",
                     b"user-agent: Lamplight-Press/1.0\nDisallow: /private/",
                     b"User-agent: *\nDisallow: /private/\nCrawl-delay: 0\n\nUser-agent: other\nDisallow: /"):
            server = self.serve({"/robots.txt": ("text/plain", text), "/private/x": ROBOTS, "/x": ROBOTS})
            fetcher = self.fetcher(server)
            self.assertRaises(fetch.Missing, fetcher.get, server.url + "/private/x")
            fetcher.get(server.url + "/x")
            self.assertEqual(server.asked, ["/robots.txt", "/x"], text)

    def test_a_group_with_only_a_delay_is_a_group(self):
        server = self.serve({"/x": ROBOTS, "/robots.txt": (
            "text/plain", b"User-agent: *\nCrawl-delay: 0\n\nUser-agent: other\nDisallow: /")})
        self.fetcher(server).get(server.url + "/x")
        self.assertEqual(server.asked, ["/robots.txt", "/x"])

    def test_redirects_to_odd_addresses(self):
        server = self.serve({"/a": ("location", "/my picture.jpg"), "/my%20picture.jpg": ("a/b", b"A"),
                             "/b": ("location", "/café.jpg"), "/caf%C3%A9.jpg": ("a/b", b"B")})
        fetcher = self.fetcher(server)
        self.assertEqual([fetcher.get(server.url + path).body for path in ("/a", "/b")], [b"A", b"B"])

    def test_the_target_of_a_redirect_is_saved_too(self):
        server = self.serve({"/a": ("location", "/b"), "/b": ("a/b", b"B")})
        fetcher = self.fetcher(server)
        for path in ("/a", "/b", "/a"):
            self.assertEqual(fetcher.get(server.url + path).body, b"B")
        self.assertEqual(server.asked, ["/robots.txt", "/a", "/b"])


class Lists(Press):
    def test_a_picture_host_without_working_robots(self):
        """Its pictures are missing, but the archive is built, and a later run tries again."""
        other = self.serve({"/robots.txt": 502, "/p.jpg": ("image/jpeg", fixture.picture(600, 400))})
        entry = self.only(fixture.simple(1) + f'<p><img src="{other.url}/p.jpg"><img src="{other.url}/q.jpg"></p>')
        self.assertEqual((entry["status"], entry["again"], len(entry["notes"])), ("built", True, 2))
        self.assertEqual(other.asked, ["/robots.txt"])
        other.pages["/robots.txt"] = ROBOTS
        self.run_press()
        self.assertEqual(other.asked, ["/robots.txt", "/robots.txt", "/p.jpg", "/q.jpg"])

    def test_an_arrow_is_not_a_next_page(self):
        self.pages_of.pages["/issue-26/"] = self.pages_of.collection(
            [fixture.BRIDGE, fixture.LAMP], '<a class="slick-next" href="#">›</a>')
        self.run_press()
        self.run_press(fresh=True)
        self.assertEqual(self.server.asked.count("/issue-26/"), 2)  # Once a run.

    def test_the_next_issue_is_another_list(self):
        for link in ('<a class="next-issue" href="/issue-25/">Next</a>', '<a rel="next" href="/issue-25/">Next</a>'):
            self.pages_of.pages["/issue-26/"] = self.pages_of.collection([fixture.BRIDGE, fixture.LAMP], link)
            self.run_press(fresh=True)
            self.assertEqual(self.report()["how-to-dig-a-canal"]["set"], "25")

    def test_a_list_that_repeats_itself_ends(self):
        for number in range(1, 9):
            page = self.pages_of.collection([fixture.NOTE_NEW, fixture.NOTE_OLD],
                                            f'<a rel="next" href="/notes/page/{number + 1}/">Older</a>')
            self.pages_of.pages["/notes/" if number == 1 else f"/notes/page/{number}/"] = page
        self.run_press()
        self.assertEqual([path for path in self.server.asked if path.startswith("/notes/")],
                         ["/notes/", "/notes/page/2/"])

    def test_malformed_links_in_the_lists(self):
        broken = '<a href="http://[x]/">x</a><a href="http://[y">y</a>'
        for path in ("/archive/", "/issue-26/"):
            kind, page = self.pages_of.pages[path]
            self.pages_of.pages[path] = (kind, page.replace(b"<main>", b"<main>" + broken.encode()))
        kind, page = self.pages_of.pages["/post-sitemap.xml"]
        page = page.replace(b"<url>", b"<url><loc>http://[x]/</loc></url><url>", 1)
        self.pages_of.pages["/post-sitemap.xml"] = (kind, page)
        self.assertEqual(self.run_press().built, 6)

    def test_a_card_without_an_article_is_in_the_report(self):
        self.pages_of.pages["/issue-25/"] = self.pages_of.collection(
            [fixture.CANAL], '<article><h3><a href="/podcast/3/">A talk</a></h3></article>')
        self.run_press()
        self.assertIn("not an article: A talk", [problem["reason"] for problem in self.problems()])

    def test_an_article_that_was_not_there_yet(self):
        page = self.pages_of.pages["/issue/the-second-lamp/"]
        self.pages_of.pages["/issue/the-second-lamp/"] = 404
        self.run_press()
        self.pages_of.pages["/issue/the-second-lamp/"] = page
        self.assertEqual(self.run_press().built, 5)  # Only `sync` looks for what is new.
        self.assertEqual(self.run_press(fresh=True).built, 6)


class Numbers(Press):
    """The number is part of a file's name, and the reader knows its place in a book by the name."""

    def test_notes_wait_until_their_list_is_whole(self):
        notes = [(f"note-{i}", f"Note {i}", ["Mia Forge"], "Rope.", "Notes") for i in range(6, 0, -1)]
        for i, note in enumerate(notes):
            self.pages_of.add(note, fixture.article(*note[1:4], fixture.simple(50 + i, 350), ""))
        self.pages_of.pages["/notes-on-progress/"] = self.pages_of.collection([])
        self.pages_of.pages["/notes/"] = self.pages_of.collection(
            notes[:3], '<a rel="next" href="/notes/page/2/">Older</a>')
        self.pages_of.pages["/notes/page/2/"] = 500
        self.run_press()
        self.assertEqual(self.report()["note-6"]["reason"], "the list Notes could not be read to its end")
        self.pages_of.pages["/notes/page/2/"] = self.pages_of.collection(notes[3:])
        self.run_press()
        self.assertEqual([piece["title"] for piece in self.catalog("notes")["pieces"]], [note[1] for note in notes])

    def grow(self) -> None:
        """An article is added at the top of an issue that is already on the card."""
        self.run_press()
        new = ("a-new-one", "A new one", ["Ada Quill"], "Fresh.", "History")
        self.pages_of.add(new, fixture.article(*new[1:4], fixture.simple(77), "Ada Quill writes."))
        self.pages_of.pages["/issue-26/"] = self.pages_of.collection([new, fixture.BRIDGE, fixture.LAMP])
        self.run_press(fresh=True)

    def books(self) -> dict[str, bytes]:
        return {path.relative_to(self.card).as_posix(): path.read_bytes() for path in self.card.rglob("*.epub")}

    def test_a_damaged_report_changes_nothing(self):
        self.grow()
        report, before, shelf = self.card / archive.REPORT, self.books(), self.catalog("26")
        for damage in (lambda: report.write_bytes(report.read_bytes()[:500]), report.unlink,
                       lambda: report.write_text("3")):
            damage()
            self.run_press()
            self.assertEqual(self.books(), before)
            self.assertEqual(self.catalog("26"), shelf)
            self.assertEqual(check.check(self.card), [])

    def test_the_file_names_are_enough_to_go_on(self):
        self.grow()
        before = self.books()
        (self.card / archive.REPORT).unlink()
        shutil.rmtree(self.card / magazine.NAME / ".catalog")
        self.run_press()
        self.assertEqual(self.books(), before)
        self.assertEqual(check.check(self.card), [])


class Lessons(Folder):
    def add(self, markdown: str):
        """The example with something more in its example."""
        return lambda text: text.replace("Then wait.\n", f"Then wait.\n\n{markdown}\n")

    def build(self, markdown: str) -> dict[str, str]:
        with zipfile.ZipFile(lesson.build(self.lesson(self.add(markdown)), self.card, self.said.append)) as book:
            pages = {name: book.read(name).decode() for name in book.namelist() if name.endswith(".xhtml")}
        self.assertEqual(check.check(self.card), [])
        return pages

    def setUp(self):
        super().setUp()
        self.said: list[str] = []

    def test_links_are_listed_on_the_last_page(self):
        pages = self.build("See [the ledger](https://ledger.example/1871?utm_source=x) and [it](https://ledger.example/2).")
        self.assertIn("See the ledger and it.", pages["example.xhtml"])
        self.assertIn('<p class="source"><em>the ledger</em><br/>ledger.example/1871</p>', pages["sources.xhtml"])
        self.assertIn("ledger.example/2", pages["sources.xhtml"])
        self.assertIn("sources.xhtml", pages["nav.xhtml"])

    def test_a_long_address_is_broken_without_a_hyphen(self):
        pages = self.build("See [the ledger](https://ledger.example/the/book/of/the/guild/of/masons/and/carpenters/1871).")
        address = pages["sources.xhtml"].partition("</em><br/>")[2].partition("</p>")[0]
        self.assertIn("/<br/>", address)
        self.assertEqual(address.replace("<br/>", ""), "ledger.example/the/book/of/the/guild/of/masons/and/carpenters/1871")

    def test_a_lesson_without_links_has_no_such_page(self):
        self.assertNotIn("sources.xhtml", self.build("Plain."))

    def test_footnotes_are_refused(self):
        for note in ("\n\n[^1]: https://ledger.example/1871", "\n\n[^1]: The ledger.", ""):
            with self.assertRaisesRegex(ValueError, "no footnotes"):
                self.build("Lime is dear.[^1]" + note)

    def test_code_keeps_its_lines(self):
        pages = self.build("```\n# not a title\nif x:\n    y = 2  # [^1]\n```")
        self.assertIn("<pre># not a title<br/>if x:<br/>    y = 2  # [^1]</pre>", pages["example.xhtml"])

    def test_files_from_any_editor(self):
        for data in (b"\xef\xbb\xbf" + EXAMPLE.read_bytes(), EXAMPLE.read_bytes().replace(b"\n", b"\r\n"),
                     EXAMPLE.read_bytes().replace(b"Then wait.", b"Then\x01 wait.\x0c")):
            path = self.folder / "lesson.md"
            path.write_bytes(data)
            lesson.build(path, self.card, self.said.append)
            self.assertEqual(check.check(self.card), [])

    def test_a_damaged_catalog_forgets_no_lesson(self):
        for title in ("One", "Two"):
            lesson.build(self.lesson(lambda text: text.replace("Why ice floats", title)), self.card)
        path = self.card / "Lessons" / ".catalog" / "all.json"
        before = json.loads(path.read_text())
        for damage in (lambda: path.write_bytes(path.read_bytes()[:200]), path.unlink):
            damage()
            lesson.build(self.lesson(lambda text: text.replace("Why ice floats", "Two")), self.card)
            self.assertEqual(json.loads(path.read_text()), before)
            self.assertEqual(check.check(self.card), [])

    def test_what_changes_on_the_way_is_said(self):
        self.build('Done ✓. <iframe src="ftp://x.example/a">Never seen</iframe>')
        self.assertTrue(any("√" in line for line in self.said), self.said)


class Reading(Folder):
    """Everything that would trouble the reader is found before it gets there, in a sentence."""

    def setUp(self):
        super().setUp()
        self.path = lesson.build(EXAMPLE, self.card)
        self.catalog = self.card / "Lessons" / ".catalog"

    def finds(self, text: str) -> None:
        found = check.check(self.card)
        self.assertTrue(any(text in line for line in found), f"{text} not in {found}")

    def rewrite(self, change) -> None:
        with zipfile.ZipFile(self.path) as book:
            parts = {name: book.read(name) for name in book.namelist()}
        change(parts)
        with zipfile.ZipFile(self.path, "w") as book:
            for name, data in parts.items():
                book.writestr(name, data)

    def test_fonts(self):
        regular = self.card / ".fonts" / "LamplightDay" / "LamplightDay-Regular.ttf"
        good = regular.read_bytes()
        regular.write_bytes(good[:300])
        self.finds("LamplightDay-Regular.ttf: the font can't be read")
        regular.unlink()
        self.finds("the font LamplightDay is not in .fonts")
        shutil.rmtree(self.card / ".fonts")
        self.finds("the font LamplightNight is not in .fonts")

    def test_the_inside_of_an_epub(self):
        def contents(parts):
            page = lxml.etree.fromstring(parts["nav.xhtml"])
            for line in list(page.iter("{*}li")):
                line.getparent().remove(line)
            parts["nav.xhtml"] = lxml.etree.tostring(page)

        def replace(name: str, old: bytes, new: bytes):
            return lambda parts: parts.update({name: parts[name].replace(old, new)})

        good = self.path.read_bytes()
        for problem, change in {
            "has the id x twice": replace("idea.xhtml", b"<h2>", b'<h2 id="x"><i id="x"/>'),
            "doesn't list the pages": contents,
            "the style sheet is empty": lambda parts: parts.update({"style.css": b""}),
            "Display-Regular.ttf: the font can't be read": lambda parts: parts.update(
                {"fonts/Display-Regular.ttf": b"font"}),
            "is said to be text/plain": replace("content.opf", b"text/css", b"text/plain"),
        }.items():
            self.path.write_bytes(good)
            self.rewrite(change)
            self.finds(problem)

    def test_odd_catalogs_are_sentences(self):
        for name, field in (("index", "issues"), ("all", "pieces")):
            path = self.catalog / f"{name}.json"
            good = json.loads(path.read_text())
            for value in (None, 3, {}, "x", [None], [3], [[]], [{}]):
                path.write_text(json.dumps(good | {field: value}))
                self.assertNotEqual(check.check(self.card), [], (name, value))
            path.write_text(json.dumps(good))

    def test_a_piece_without_a_date(self):
        path = self.catalog / "all.json"
        catalog = json.loads(path.read_text())
        catalog["pieces"][0]["published"] = ""
        path.write_text(json.dumps(catalog))
        self.finds("it has no date of publication")

    def test_an_issue_listed_twice(self):
        path = self.catalog / "index.json"
        index = json.loads(path.read_text())
        path.write_text(json.dumps(index | {"issues": index["issues"] * 2}))
        self.finds("all is listed 2 times")

    def test_files_the_computer_leaves(self):
        for name in (".DS_Store", "._01 Why ice floats.epub", ".catalog/._all.json", ".catalog/sent.json"):
            (self.card / "Lessons" / name).write_bytes(b"x")
        self.assertEqual(check.check(self.card), [])
        load.usb(self.card, self.new_folder("reader"), lambda text: None)
        self.assertFalse([path for path in (self.folder / "reader").rglob("*") if path.name.startswith((".DS", "._"))])

    def new_folder(self, name: str) -> Path:
        path = self.folder / name
        path.mkdir()
        return path


class Cable(Folder):
    def setUp(self):
        super().setUp()
        lesson.build(EXAMPLE, self.card)
        self.reader = self.folder / "reader"
        self.reader.mkdir()

    def load(self, **more) -> None:
        load.usb(self.card, self.reader, lambda text: None, **more)

    def test_a_folder_that_is_not_the_reader(self):
        (self.reader / "Letters").mkdir()
        with self.assertRaisesRegex(load.LoadError, "doesn't look like the reader's card"):
            self.load()
        self.assertEqual([path.name for path in self.reader.iterdir()], ["Letters"])
        self.load(any_folder=True)
        self.load()  # It has fonts now.

    def test_cards_that_are_as_good_as_empty(self):
        (self.reader / ".Trashes").mkdir()
        (self.reader / "System Volume Information").mkdir()
        self.load()

    def test_a_folder_inside_the_card_folder(self):
        inside = self.card / "reader"
        inside.mkdir()
        self.assertRaises(load.LoadError, load.usb, self.card, inside, print)

    def test_a_full_card(self):
        def full(source, target):
            Path(target).write_bytes(b"half")
            raise OSError(28, "No space left on device")

        with mock.patch.object(load.shutil, "copyfile", full), self.assertRaisesRegex(load.LoadError, "No space left"):
            self.load()
        self.assertEqual([path for path in self.reader.rglob("*") if path.is_file()], [])

    def test_a_card_that_can_not_be_read(self):
        self.load()
        with mock.patch.object(load.filecmp, "cmp", side_effect=OSError(5, "Input/output error")):
            self.assertRaisesRegex(load.LoadError, "Input/output error", self.load)


class Air(Folder):
    """Over Wi-Fi a book is sent when it changed, and only then."""

    def setUp(self):
        super().setUp()
        self.book = lesson.build(EXAMPLE, self.card)
        self.reader = fixture.Reader(self.folder / "reader")
        self.addCleanup(self.reader.close)
        (self.reader.root / "Lessons" / ".catalog").mkdir(parents=True)
        self.there = self.reader.root / "Lessons" / self.book.name

    def load(self) -> tuple[int, int]:
        """How many books were sent, and how many were read back to compare them."""
        self.reader.uploads.clear()
        self.reader.downloads.clear()
        load.wifi(self.card, self.reader.host, lambda text: None)
        return tuple(sum(path.endswith(".epub") for path in paths)
                     for paths in (self.reader.uploads, self.reader.downloads))

    def change_one_byte(self) -> None:
        data = bytearray(self.book.read_bytes())
        data[-1] ^= 1
        self.book.write_bytes(data)

    def test_a_correction_of_the_same_size(self):
        self.assertEqual(self.load(), (1, 0))
        self.assertEqual(self.load(), (0, 0))
        self.change_one_byte()
        self.assertEqual(self.load()[0], 1)
        self.assertEqual(self.there.read_bytes(), self.book.read_bytes())
        self.assertEqual(self.load(), (0, 0))

    def test_books_that_are_not_on_the_list(self):
        """They came before there was one, or the last run was cut off before it was written."""
        shutil.copyfile(self.book, self.there)
        self.assertEqual(self.load(), (0, 1))
        self.assertEqual(self.load(), (0, 0))

    def test_books_that_came_by_cable(self):
        load.usb(self.card, self.reader.root, lambda text: None, any_folder=True)
        self.assertEqual(self.load(), (0, 0))
        self.change_one_byte()
        self.assertEqual(self.load()[0], 1)

    def test_a_damaged_list_is_only_slower(self):
        self.load()
        for text in ("{", "[1]", "3", "null"):
            (self.reader.root / "Lessons" / ".catalog" / load.SENT).write_text(text)
            self.assertEqual(self.load(), (0, 1), text)


class Command(Folder):
    def press(self, *args) -> object:
        with contextlib.redirect_stdout(io.StringIO()):
            try:
                main.run(main.arguments([str(arg) for arg in args]))
            except SystemExit as end:
                return end.code
        return 0

    def test_articles_can_not_get_into_a_repository(self):
        repository = self.folder / "code"
        subprocess.run(["git", "init", "-q", str(repository)], check=True)
        (repository / ".gitignore").write_text("/card\n*.epub\n")
        fixture.fonts(repository / "card")
        self.assertEqual(self.press("lesson", EXAMPLE, "--card", repository / "card"), 0)
        for args in (("lesson", EXAMPLE, "--card", repository / "mine"), ("lesson", EXAMPLE, "--card", repository),
                     ("archive", "--card", repository / "card", "--cache", repository / "deep" / "saved"),
                     ("sync", "--card", repository / "mine", "--cache", self.folder / "cache")):
            self.assertIn("could be committed", self.press(*args))
        self.assertEqual(sorted(path.name for path in repository.iterdir()), [".git", ".gitignore", "card"])

    def test_two_runs_at_once(self):
        with files.only_one(self.card):
            self.assertIn("Another press is working", self.press("lesson", EXAMPLE, "--card", self.card))
        with files.only_one(self.folder / "cache"):
            self.assertIn("Another press is working", self.press(
                "archive", "--card", self.card, "--cache", self.folder / "cache"))
        self.assertEqual(self.press("lesson", EXAMPLE, "--card", self.card), 0)

    def test_a_full_disk_is_a_sentence(self):
        server = self.serve({})
        with mock.patch.object(magazine, "SITE", server.url), mock.patch.object(fetch, "PAUSE", 0), \
                mock.patch.object(files.os, "fsync", side_effect=OSError(28, "No space left on device")):
            code = self.press("archive", "--card", self.card, "--cache", self.folder / "cache")
        self.assertRegex(code, "^Stopped. .*No space left on device")

    def test_a_folder_that_is_not_there(self):
        for args in (("check",), ("load", "--usb", self.folder)):
            self.assertIn("is not a folder", self.press(*args, "--card", self.folder / "typo"))
        self.assertFalse((self.folder / "typo").exists())

    def test_any_folder(self):
        self.press("lesson", EXAMPLE, "--card", self.card)
        (self.folder / "usb" / "Letters").mkdir(parents=True)
        self.assertIn("--any-folder", self.press("load", "--usb", self.folder / "usb", "--card", self.card))
        self.assertEqual(self.press("load", "--usb", self.folder / "usb", "--any-folder", "--card", self.card), 0)


class Reports(unittest.TestCase):
    def test_repeated_lines_are_counted(self):
        from press.record import Record
        record = Record()
        for _ in range(3):
            record.drop("adverts", "Buy the tote bag")
            record.note("kept")
        record.drop("adverts")
        self.assertEqual(record.left_out, ["adverts: Buy the tote bag (4 words), 3 times"])
        self.assertEqual(record.notes, ["kept"])

    def test_addresses_that_can_not_be_read(self):
        self.assertEqual(words.join("https://x.example/a/", "../b"), "https://x.example/b")
        for address in ("http://[x]/", "http://[", None):
            self.assertEqual(words.join("https://x.example/a/", address), "")


if __name__ == "__main__":
    unittest.main()
