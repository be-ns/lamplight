"""Tests of tools/press against an invented magazine on a local server. Nothing here uses the network.

    pip install -r tools/press/requirements.txt
    python3 -m unittest discover -s tools/test -p "test_press*.py"
"""

import io
import json
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
import zipfile
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tools" / "test")]

import lxml.etree
import lxml.html
from PIL import Image

import press_fixture as fixture
from press import __main__ as main
from press import (archive, body, catalog, check, epub, fetch, files, lesson, load, magazine, opener, pictures,
                   sheet, words)

EXAMPLE = ROOT / "tools" / "press" / "examples" / "why-ice-floats.md"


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


class Words(unittest.TestCase):
    def test_file_names_are_plain_and_short(self):
        self.assertEqual(words.file_name(7, "The price of a bridge"), "07 The price of a bridge.epub")
        self.assertEqual(words.file_name(1, "Crème brûlée & Ørsted’s “law”?"), "01 Creme brulee and Orsteds law.epub")
        self.assertEqual(words.file_name(3, "日本"), "03 Untitled.epub")
        for title in ("A very long title about nothing in particular that goes on and on", "x" * 200, "a " * 90):
            name = words.file_name(12, title)
            self.assertLessEqual(len(name), 60)
            self.assertRegex(name, r"^12 [A-Za-z0-9 ]*[A-Za-z0-9]\.epub$")

    def test_counting(self):
        self.assertEqual(words.count("Two-thirds of it – about 4.5% – isn’t here …"), 7)
        root = lxml.html.fromstring("<div><p>One<b>two</b></p><p>three</p>four<br>five<!-- six --></div>")
        self.assertEqual(words.plain(root), "Onetwo three four five")
        self.assertEqual([words.minutes(n) for n in (1, 230, 231, 2300)], [1, 1, 2, 10])
        self.assertTrue(words.within(98, 100))
        self.assertFalse(words.within(97, 100))
        self.assertEqual([words.roman(n) for n in (1, 4, 9, 26, 49)], ["I", "IV", "IX", "XXVI", "XLIX"])


class Robots(unittest.TestCase):
    def allows(self, text: str, path: str) -> bool:
        return fetch.Robots(text).allows("https://site.example" + path)

    def test_rules(self):
        text = "User-agent: *\nDisallow: /a\nAllow: /a/open\nDisallow: /*.pdf$\nDisallow: /q?x=\n"
        for path, allowed in {"/": True, "/a": False, "/a/b": False, "/a/open/1": True, "/x.pdf": False,
                              "/x.pdf?y": True, "/q?x=1": False, "/q": True, "/%61": False}.items():
            self.assertEqual(self.allows(text, path), allowed, path)

    def test_groups(self):
        text = "User-agent: other\nDisallow: /\n\nUser-agent: Lamplight-Press\nUser-agent: more\nDisallow: /mine\n"
        self.assertTrue(self.allows(text, "/x"))
        self.assertFalse(self.allows(text, "/mine"))
        self.assertFalse(self.allows("User-agent: *\nDisallow: /", "/x"))
        self.assertTrue(self.allows("User-agent: *\nDisallow:", "/x"))
        self.assertEqual(fetch.Robots("User-agent: *\nCrawl-delay: 7\nDisallow: /x").delay, 7)


class Fetching(Folder):
    def test_robots_come_first_and_pages_are_asked_for_once(self):
        server = self.serve({"/robots.txt": ("text/plain", b""), "/a": ("text/html", b"A")})
        self.assertEqual(self.fetcher(server).get(server.url + "/a#part").body, b"A")
        self.assertEqual(self.fetcher(server).get(server.url + "/a").body, b"A")
        self.assertEqual(server.asked, ["/robots.txt", "/a"])
        self.assertEqual(server.agents, {"lamplight-press (personal reading copy)"})

    def test_a_missing_page_is_not_asked_for_again(self):
        server = self.serve({})
        for _ in range(2):
            with self.assertRaises(fetch.Missing):
                self.fetcher(server).get(server.url + "/gone")
        self.assertEqual(server.asked.count("/gone"), 1)

    def test_what_robots_forbid_is_not_asked_for(self):
        server = self.serve({"/robots.txt": ("text/plain", b"User-agent: *\nDisallow: /no"), "/no": ("a/b", b""),
                             "/go": ("location", "/no")})
        for path in ("/no", "/go"):
            with self.assertRaisesRegex(fetch.Missing, "robots"):
                self.fetcher(server).get(server.url + path)
        self.assertNotIn("/no", server.asked)

    def test_a_refusal_stops_at_once(self):
        for status in (403, 429, 503):
            server = self.serve({"/a": status, "/b": ("text/html", b"B")})
            with self.assertRaisesRegex(fetch.Stop, str(status)):
                self.fetcher(server).get(server.url + "/a")
            self.assertEqual(server.asked, ["/robots.txt", "/a"])

    def test_robots_that_fail_stop_the_run(self):
        server = self.serve({"/robots.txt": 500, "/a": ("text/html", b"A")})
        with self.assertRaises(fetch.Stop):
            self.fetcher(server).get(server.url + "/a")
        self.assertEqual(server.asked, ["/robots.txt"])

    def test_a_site_that_is_not_there_stops_the_run(self):
        server = fixture.Server({})
        server.close()
        with self.assertRaisesRegex(fetch.Stop, "can't be reached"):
            self.fetcher(server).get(server.url + "/a")

    def test_a_picture_host_that_refused_is_left_alone(self):
        ours, theirs = self.serve({}), self.serve({"/p.jpg": 403})
        with self.assertRaises(fetch.Stop):
            self.fetcher(ours).get(theirs.url + "/p.jpg")
        with self.assertRaisesRegex(fetch.Missing, "refused earlier"):
            self.fetcher(ours).get(theirs.url + "/p.jpg")
        self.assertEqual(theirs.asked, ["/robots.txt", "/p.jpg"])

    def test_the_site_under_www_is_still_the_site(self):
        fetcher = fetch.Fetcher(self.folder / "cache", "https://site.example", 0)
        with mock.patch.object(fetcher.opener, "open", side_effect=OSError("no route")) as asked:
            for _ in range(2):
                with self.assertRaisesRegex(fetch.Stop, "can't be reached"):
                    fetcher.get("https://www.site.example/a")
        self.assertEqual(asked.call_count, 2)

    def test_requests_are_apart(self):
        self.assertEqual(fetch.PAUSE, 2.0)
        server = self.serve({"/a": ("text/html", b"A"), "/b": ("text/html", b"B")})
        fetcher, start = self.fetcher(server, pause=0.15), time.monotonic()
        fetcher.get(server.url + "/a")
        fetcher.get(server.url + "/b")
        self.assertGreaterEqual(time.monotonic() - start, 0.3)
        slow = self.serve({"/robots.txt": ("text/plain", b"User-agent: *\nCrawl-delay: 0.4"), "/a": ("a/b", b"")})
        start = time.monotonic()
        self.fetcher(slow).get(slow.url + "/a")
        self.assertGreaterEqual(time.monotonic() - start, 0.4)

    def test_a_damaged_cache_is_repaired_one_page_at_a_time(self):
        server = self.serve({"/a": ("text/html", b"A"), "/b": ("text/html", b"B"), "/c": ("text/html", b"C")})
        fetcher = self.fetcher(server)
        for path in "abc":
            fetcher.get(f"{server.url}/{path}")
        fetcher._paths(server.url + "/a")[0].write_bytes(b"half")
        fetcher._paths(server.url + "/b")[1].write_bytes(b"{")
        server.asked.clear()
        fetcher = self.fetcher(server)
        self.assertEqual([fetcher.get(f"{server.url}/{path}").body for path in "abc"], [b"A", b"B", b"C"])
        self.assertEqual(server.asked, ["/robots.txt", "/a", "/b"])
        self.assertEqual(len(list((self.folder / "cache").rglob("*.bad"))), 2)


def page(markup: str, url: str = magazine.SITE + "/issue/x/") -> fetch.Page:
    return fetch.Page(url, markup.encode(), "text/html")


class Site(unittest.TestCase):
    def test_a_collection_page(self):
        pages = fixture.Magazine().pages
        found = magazine.listed(page(pages["/issue-26/"][1].decode()))
        self.assertEqual([piece.title for piece in found], ["The price of a bridge", "The second lamp"])
        lead = found[0]
        self.assertEqual(lead.url, "https://worksinprogress.co/issue/the-price-of-a-bridge/")
        self.assertEqual(lead.authors, ["Ada Quill", "Tom Rivet"])
        self.assertEqual(lead.standfirst, "Why a town paid for the same stones three times.")
        self.assertEqual(lead.topic, "History")

    def test_bylines(self):
        for markup, names in {"<div><p>Words by <a>A B</a> &amp; <a>C D</a></p></div>": ["A B", "C D"],
                              "<div><span>Words by</span> <a>A B</a></div>": ["A B"],
                              "<div><p>Words by A B, C D and E F</p></div>": ["A B", "C D", "E F"],
                              "<div><p>Other words by nobody</p></div>": []}.items():
            card = lxml.html.fromstring(f"<article><h3>Title</h3>{markup}</article>")
            self.assertEqual(magazine.authors(card)[0], names, markup)

    def test_what_is_an_article(self):
        for address, name in {"/issue/a-b/": "a-b", "https://www.worksinprogress.co/issue/a-b": "a-b",
                              "https://elsewhere.example/issue/a-b/": "", "/issue/editor-role/": "",
                              "/issue/works-in-progress": "", "/issue-26/": "", "/issue/a/b/": ""}.items():
            self.assertEqual(magazine.slug(address), name, address)

    def test_collections_go_from_the_newest_issue(self):
        found = magazine.collections([f"{magazine.SITE}/issue-{n}/" for n in ("09", "26", "10", "26")])
        self.assertEqual([c.key for c in found], ["26", "10", "09", "special", "notes", "notes-on-progress", "nop"])
        self.assertEqual((found[2].label, found[2].numeral, found[2].kind), ("Issue 9", "IX", "issue"))

    def test_a_sitemap_without_its_pictures(self):
        self.assertEqual(magazine.sitemap(page(fixture.Magazine.sitemap(["/issue/a/"])[1].decode())),
                         ["https://worksinprogress.co/issue/a/"])
        self.assertRaises(ValueError, magazine.sitemap, page(""))

    def test_an_article_without_its_boxes(self):
        pages = fixture.Magazine().pages
        known = magazine.listed(page(pages["/issue-26/"][1].decode()))[0]
        found = magazine.article(page(pages["/issue/the-price-of-a-bridge/"][1].decode(), known.url), known)
        self.assertEqual((found.title, found.standfirst, found.authors, found.published),
                         ("The price of a bridge", known.standfirst, known.authors, "2026-03-05"))
        self.assertEqual(found.bio, "Ada Quill is a clerk who lives by the river.")
        text = words.plain(found.text)
        self.assertTrue(text.startswith(fixture.prose(1, 60)[:40]))
        self.assertTrue(text.endswith("The ledger was found in a hat box. ↩"))
        for left in ("newsletter", "Share this", "printed magazine", "More like this", "minute read", "Words by"):
            self.assertNotIn(left, text)
        self.assertEqual(set(found.left_out), {"newsletter", "adverts", "share tools", "other articles", "labels"})
        self.assertEqual(found.words, words.count(text))

    def test_nothing_large_is_taken_for_a_box(self):
        text = "".join(f"<p>{fixture.prose(i, 60)}</p>" for i in range(5))
        known = magazine.Listed(magazine.SITE + "/issue/x/", "X", ["A B"], "", "")
        found = magazine.article(page(f'<main><h1>X</h1><div class="post-share-wrapper">{text}</div></main>'), known)
        self.assertEqual(found.words, words.count(words.plain(lxml.html.fromstring(f"<div>{text}</div>"))))

    def test_an_article_in_several_sections_is_kept_whole(self):
        parts = "".join(f"<section><p>{fixture.prose(i, 60)}</p></section>" for i in range(3))
        found = magazine.article(page(f"<main><h1>X</h1>{parts}<p>A B is a writer.</p></main>"),
                             magazine.Listed(magazine.SITE + "/issue/x/", "X", ["A B"], "", ""))
        self.assertEqual(found.bio, "A B is a writer.")
        self.assertGreaterEqual(found.words, 180)
        self.assertEqual(words.count(words.plain(found.text)), found.words)

    def test_a_page_without_text_is_an_error(self):
        known = magazine.Listed(magazine.SITE + "/issue/x/", "X", [], "", "")
        for markup in ("", "<main></main>", "<main><h1>X</h1><script>words = 1</script></main>"):
            with self.assertRaises(ValueError):
                magazine.article(page(markup), known)


class Shown:
    """Stands in for Pictures and shows what it was asked for."""

    def __init__(self):
        self.notes = []

    def picture(self, address, alt, caption):
        return f"[{address}|{alt}|{caption}]"

    def table(self, rows, header, caption):
        return f"[table {len(rows)}x{len(rows[0])} {header} {caption}]"

    def code(self, title, address):
        return f"[{title}|{address}]"


class Bodies(unittest.TestCase):
    def body(self, markup: str) -> body.Body:
        made = body.Body(lxml.html.fromstring(f"<div>{markup}</div>"), "https://site.example/a/", Shown())
        lxml.etree.fromstring(f"<div>{made.markup}</div>")
        return made

    def test_paragraphs_and_inline_marks(self):
        long = "word " * 40
        self.assertEqual(self.body(f"<p>{long}</p> <p><i>a</i> &lt; <b>b</b><span> c</span></p><p> &nbsp;<em></em></p>")
                         .markup, f'<p class="first">{long.strip()}</p>\n<p><em>a</em> &lt; <strong>b</strong> c</p>')
        self.assertEqual(self.body("<h2>Head</h2><p>Text<br><br></p>loose <p>x</p>").markup,
                         '<h2>Head</h2>\n<p class="open">Text</p>\n<p>loose</p>\n<p>x</p>')

    def test_a_picture_splits_its_paragraph(self):
        self.assertEqual(self.body('<h2>H</h2><p><em>a <a href="/big"><img src="p.jpg" alt="P"></a> b</em></p>').markup,
                         '<h2>H</h2>\n<p class="open"><em>a</em></p>\n[https://site.example/a/p.jpg|P|]\n<p><em>b</em></p>')

    def test_links_are_listed_and_not_marked(self):
        made = self.body('<p>See <a href="https://x.example/1">one</a>, <a href="../2">two</a>, '
                         '<a href="https://x.example/1">again</a>, <a href="mailto:a">mail</a> <a>none</a>.</p>')
        self.assertEqual(made.sources, [("one", "https://x.example/1"), ("two", "https://site.example/2")])
        self.assertNotIn("<a", made.markup)

    def test_notes_stay_links(self):
        made = self.body('<p>Text<sup><a id="r" href="#note-9">9</a></sup> and <a href="#later">a long way down</a></p>'
                         '<ol><li id="note-9"><p>The note. <a href="#r">↩</a></p></li></ol><h2 id="later">Later</h2>')
        self.assertIn('<sup><a href="#n1">9</a></sup> and a long way down', made.markup)
        self.assertIn('<li id="n1">\nThe note.\n</li>', made.markup)
        self.assertNotIn("↩", made.markup)
        self.assertEqual(made.sources, [])

    def test_quotes_and_lists(self):
        self.assertEqual(self.body("<blockquote> <p></p></blockquote><ul><li></li></ul>").markup, "")
        self.assertEqual(self.body("<blockquote>Said.</blockquote>").markup,
                         '<blockquote>\n<p class="open">Said.</p>\n</blockquote>')
        self.assertEqual(self.body("<ul><li><p>a</p><p>b</p></li><li>c<ol><li>d</li></ol></li></ul>").markup
                         .replace("\n", ""), "<ul><li>a<br/>b</li><li>c<ol><li>d</li></ol></li></ul>")

    def test_figures(self):
        made = self.body('<figure><img src="a.jpg"><img src="b.jpg"><figcaption>Two. <a href="https://x.example/">X</a>'
                         "</figcaption></figure>")
        self.assertEqual(made.markup, "[https://site.example/a/a.jpg||]\n[https://site.example/a/b.jpg||Two. X]")
        self.assertEqual(made.sources, [("X", "https://x.example/")])
        self.assertEqual(self.body('<div class="wp-caption"><img src="a.jpg"><p class="wp-caption-text">One</p></div>')
                         .markup, "[https://site.example/a/a.jpg||One]")
        self.assertEqual(self.body("<figure><figure><img src=a.jpg><figcaption>In</figcaption></figure>"
                                   "<figcaption>Out</figcaption></figure>").markup,
                         '[https://site.example/a/a.jpg||In]\n<p class="caption">Out</p>')

    def test_the_best_picture_is_chosen(self):
        for markup, chosen in {
            '<img src="s.jpg" srcset="s.jpg 300w, m.jpg 1300w, l.jpg 4000w">': "m.jpg",
            '<img src="s.jpg" srcset="s.jpg 300w, m.jpg 900w">': "m.jpg",
            '<img src="data:image/gif;base64,x" data-src="real.jpg">': "real.jpg",
            '<picture><source srcset="w.webp 1600w"><img src="s.jpg"></picture>': "w.webp",
        }.items():
            self.assertEqual(self.body(markup).markup, f"[https://site.example/a/{chosen}||]", markup)
        self.assertEqual(self.body('<img src="data:x"><img width="1" src="/dot.gif">').markup, "")

    def test_players_become_a_title_and_an_address(self):
        self.assertEqual(self.body('<iframe title="T" src="https://www.youtube.com/embed/a-1?start=9"></iframe>').markup,
                         "[T|https://youtu.be/a-1?t=9]")
        self.assertEqual(self.body('<video><source src="/v.mp4"></video>').markup,
                         "[site.example|https://site.example/v.mp4]")

    def test_tables(self):
        small = self.body("<table><caption>C</caption><tr><th>A<th>B</tr><tr><td rowspan=2>1<td>2</tr><tr><td>3</table>")
        self.assertEqual(small.markup.replace("\n", ""),
                         '<p class="caption">C</p><table><tr><th>A</th><th>B</th></tr><tr><td>1</td><td>2</td></tr>'
                         "<tr><td></td><td>3</td></tr></table>")
        wide = self.body("<figure><table><tr><td colspan=3>A<td>B</table><figcaption>Cap</figcaption></figure>")
        self.assertEqual(wide.markup, "[table 1x4 False Cap]")
        self.assertEqual(self.body("<table><tr><td><img src=a.jpg><td>Text</table>").markup,
                         '[https://site.example/a/a.jpg||]\n<p class="open">Text</p>')


class Pictures(Folder):
    def fitted(self, data: bytes) -> tuple[Image.Image, bool]:
        out, turned = pictures.fit(data)
        image = Image.open(io.BytesIO(out))
        self.assertEqual((image.format, image.mode, image.width), ("JPEG", "L", 424))
        self.assertLessEqual(image.height, 640)
        self.assertFalse(image.info.get("progressive"))
        return image, turned

    def test_sizes(self):
        for size, height, sideways in (((1400, 1000), 303, False), ((1000, 3000), 640, False), ((100, 50), 50, False),
                                       ((400, 100), 100, False), ((1600, 500), 640, True), ((1599, 1000), 265, False)):
            image, turned = self.fitted(fixture.picture(*size))
            self.assertEqual((image.height, turned), (height, sideways), size)

    def test_the_type_comes_from_the_bytes(self):
        for kind, mode in (("PNG", "RGBA"), ("GIF", "P"), ("WEBP", "RGB"), ("PNG", "1"), ("PNG", "L")):
            self.fitted(fixture.picture(500, 400, kind, "RGB" if mode in ("P", "1", "L") else mode))
        image, _ = self.fitted(fixture.picture(424, 300, "PNG", "RGBA"))
        self.assertGreater(image.getpixel((420, 5)), 250)  # See-through parts are paper.

    def test_a_pale_picture_gets_full_contrast(self):
        pale = Image.linear_gradient("L").resize((424, 300)).point(lambda v: 100 + v // 5)
        out = io.BytesIO()
        pale.save(out, "PNG")
        low, high = self.fitted(out.getvalue())[0].getextrema()
        self.assertLess(low, 10)
        self.assertGreater(high, 245)

    def pages(self, load) -> pictures.Pictures:
        return pictures.Pictures(load, "piece", self.card / ".fonts", self.folder / "redraws")

    def test_an_unreadable_picture_is_noted_and_its_caption_stays(self):
        for data in (b"", b"<svg/>", fixture.picture(500, 400)[:2000]):
            shown = self.pages(lambda address: data)
            markup = shown.picture("x", "A pier", "In fog.")
            self.assertIn("Picture not available. A pier", markup)
            self.assertIn('<p class="caption">In fog.</p>', markup)
            self.assertEqual((len(shown.notes), shown.files), (1, {}))

    def test_a_picture_leaves_room_for_its_caption(self):
        shown = self.pages(lambda address: fixture.picture(1000, 3000))
        shown.picture("x", "", "A caption of about sixty letters, which takes two or three lines.")
        height = Image.open(io.BytesIO(shown.files["images/01.jpg"])).height
        self.assertLessEqual(height + 3 * sheet.LINE, sheet.HEIGHT)

    def test_wide_tables(self):
        shown = self.pages(None)
        rows = fixture.WIDE_TABLE[:1] + fixture.WIDE_TABLE[1:] * 12
        markup = shown.table(rows, True, "Barrels.")
        self.assertGreater(len(shown.files), 1)
        self.assertEqual(markup.count('class="plate"'), len(shown.files))
        self.assertEqual(markup.count("Barrels."), 1)
        carried = lxml.etree.fromstring(f"<body>{markup}</body>").xpath("//@data-words")
        self.assertEqual([int(n) for n in carried], [words.count(" ".join(" ".join(row) for row in rows))])
        for data in shown.files.values():
            image = Image.open(io.BytesIO(data))
            self.assertEqual((image.size, image.mode), ((424, 640), "L"))
            self.assertLess(image.getextrema()[0], 50)

    def test_a_table_too_large_for_a_picture_becomes_text(self):
        rows = [[f"Name{c}" for c in range(4)], ["key"] + [fixture.prose(c, 200) for c in range(3)]]
        shown = self.pages(None)
        document = lxml.etree.fromstring(f"<body>{shown.table(rows, True, '')}</body>")
        self.assertEqual(body.words_in(document), words.count(" ".join(" ".join(row) for row in rows)))
        self.assertEqual((shown.files, len(shown.notes)), ({}, 1))

    def redraws(self, first: dict, second: dict | None, mode: str = "1", size: tuple = (424, 300)) -> None:
        folder = self.folder / "redraws"
        folder.mkdir(exist_ok=True)
        Image.new(mode, size, 1).save(folder / "piece-1.png")
        (folder / "piece-1.json").write_text(json.dumps(first))
        (folder / "piece-1.second.json").unlink(missing_ok=True)
        if second is not None:
            (folder / "piece-1.second.json").write_text(json.dumps(second))

    def test_a_redraw_goes_before_its_original(self):
        reading = {"axis": [0, 200], "values": {"2010": 100, "2020": 150}}
        self.redraws(reading, {"axis": [0, 200], "values": {"2010": 106, "2020": 144}})
        shown = self.pages(lambda address: fixture.picture(800, 600))
        markup = shown.picture("x", "A chart", "Caption.")
        self.assertEqual((list(shown.files), shown.notes), (["images/01.jpg", "images/02.png"], []))
        self.assertLess(markup.index("02.png"), markup.index("Redrawn. Next page: the original."))
        self.assertLess(markup.index("Redrawn."), markup.index("01.jpg"))
        self.assertEqual(markup.count('class="plate"'), 2)

    def test_a_redraw_that_can_not_be_trusted_is_not_used(self):
        good = {"axis": [0, 200], "values": {"2010": 100}}
        for second, reason, look in (({"values": {"2010": 106.1}}, "3%", {}), (None, "second.json", {}),
                                     ({"values": {"2011": 100}}, "same values", {}), ({}, "can't be read", {}),
                                     ({"values": {"2010": float("nan")}}, "3%", {}),
                                     (good, "1-bit", {"mode": "L"}), (good, "1-bit", {"size": (400, 300)}),
                                     (good, "taller", {"size": (424, 700)})):
            self.redraws(good, second, **look)
            shown = self.pages(lambda address: fixture.picture(800, 600))
            shown.picture("x", "", "")
            self.assertEqual(list(shown.files), ["images/01.jpg"])
            self.assertRegex(shown.notes[0], reason)

    def test_qr_codes(self):
        image = Image.open(io.BytesIO(pictures.qr("https://youtu.be/abc")))
        self.assertEqual((image.mode, image.width), ("1", 424))
        self.assertLessEqual(image.height, 240)


class Openers(Folder):
    def stack(self, title: str, room: int = 400) -> list:
        lines = opener.stack(title, opener.Face(archive.display_font(self.card / ".fonts")), room)
        self.assertEqual(" ".join(text for text, _ in lines).split(), title.split())
        return lines

    def test_sizes(self):
        self.assertEqual(self.stack("The price of a bridge"),
                         [["The", 14], ["price", 34], ["of a", 14], ["bridge", 34]])
        self.assertEqual(self.stack("Growing cathedrals"), [["Growing", 34], ["cathedrals", 34]])
        self.assertEqual(self.stack("Constantinople"), [["Constantinople", 25]])
        self.assertLess(self.stack("Supercalifragilisticexpialidocious")[0][1], 25)
        self.assertEqual(self.stack("To be or not to be"), [["To be or", 34], ["not to be", 34]])

    def test_a_long_title_gets_smaller(self):
        lines = self.stack("Everything " * 12, 300)
        self.assertLessEqual(sum(opener.height(points) for _, points in lines), 300)

    def test_the_page_is_full_and_not_more(self):
        for standfirst in ("Short.", "A longer line about the matter. " * 5):
            markup = lxml.etree.fromstring(opener.page([["Price", 34]], standfirst, "Ada Quill", "4 minutes"))
            room = int(markup.get("style").split()[1][:-2])
            gap = int(markup.find("p[@class='byline']").get("style").split()[1][:-2])
            used = opener.height(34) + room + gap + -(-len(standfirst) // 30) * 34 + 2 * 34 + 17 + 10
            self.assertLessEqual(used, sheet.HEIGHT)
            self.assertGreater(used, sheet.HEIGHT - 60)


class Sheets(unittest.TestCase):
    def test_every_rule_is_known_to_the_firmware(self):
        self.assertEqual(sheet.problems(sheet.STYLE), [])

    def test_unknown_rules_are_found(self):
        for rule in ("p { letter-spacing: 1px }", "p { display: flex }", "p { position: absolute }", "p + p { margin: 0 }",
                     "p[x] { margin: 0 }", "p:nth-child(2) { margin: 0 }", "@media print { }", "p { margin: 2vw }",
                     "p { float: right }", "p { columns: 2 }"):
            self.assertEqual(len(sheet.problems(rule)), 1, rule)

    def test_the_list_matches_the_firmware(self):
        parser = (ROOT / "lib/Epub/Epub/css/CssParser.cpp").read_text()
        for name in sheet.PROPERTIES:
            name = "border" if name.startswith("border-") else name
            self.assertIn(f'"{name}"', parser)


class Magazine(Folder):
    """The whole way, from the site to a checked card."""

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
        return {words.squeeze(entry["url"]).rstrip("/").rpartition("/")[2]: entry for entry in report["articles"]}

    def catalog(self, name: str) -> dict:
        return json.loads((self.card / magazine.NAME / ".catalog" / f"{name}.json").read_text())

    def test_everything_is_built_and_checked(self):
        work = self.run_press()
        self.assertEqual((work.built, work.missing), (6, 0))
        self.assertEqual(check.check(self.card), [])
        index = self.catalog("index")
        self.assertEqual([(i["key"], i["kind"], i["numeral"], i["year"], i["pieces"]) for i in index["issues"]],
                         [("26", "issue", "XXVI", 2026, 2), ("25", "issue", "XXV", 2025, 1),
                          ("special", "special", "", 2025, 1), ("notes", "notes", "", 2025, 2)])
        self.assertEqual(index["issues"][0]["lead"], "The price of a bridge")
        lead = self.catalog("26")["pieces"][0]
        self.assertEqual((lead["file"], lead["order"], lead["author"], lead["topic"], lead["published"], lead["shelf"]),
                         ("01 The price of a bridge.epub", 1, "Ada Quill and Tom Rivet", "History", "2026-03-05", "new"))
        self.assertEqual(self.catalog("25")["pieces"][0]["shelf"], "back")
        self.assertEqual([(p["title"], p["order"]) for p in self.catalog("notes")["pieces"]],
                         [("A note on rope", 2), ("A note on tar", 1)])

    def test_the_epub_of_the_lead(self):
        self.run_press()
        with zipfile.ZipFile(self.card / magazine.NAME / "26" / "01 The price of a bridge.epub") as book:
            parts = {name: book.read(name) for name in book.namelist()}
        text = parts["text.xhtml"].decode()
        self.assertIn('<p class="first">', text)
        self.assertIn('<h2>What the masons knew</h2>\n<p class="open">', text)
        self.assertIn('<a href="#n1">1</a>', text)
        self.assertIn("The north pier in fog. Picture by A. Lens", text)
        self.assertIn('class="made">A tour of the pier</h4>', text)
        self.assertNotIn("Your browser", text)
        self.assertEqual(parts["sources.xhtml"].decode().count('class="source"'), 2)
        self.assertIn("ledger.example/lime?year=1871", parts["sources.xhtml"].decode())
        last = words.plain(lxml.etree.fromstring(parts["end.xhtml"]))
        for part in ("Ada Quill is a clerk", "By Ada Quill and Tom Rivet", "5 March 2026", "/issue/the-price-of-a-bridge/"):
            self.assertIn(part, last)
        self.assertLess(len(parts["fonts/Display-Regular.ttf"]), 20000)
        self.assertEqual(sum(name.startswith("images/") for name in parts), 5)

    def test_the_order_of_requests(self):
        self.run_press()
        self.assertEqual(self.server.asked[0], "/robots.txt")
        self.assertEqual(len(self.server.asked), len(set(self.server.asked)))
        asked = [path for path in self.server.asked if path.startswith("/issue/")]
        self.assertEqual(asked, [f"/issue/{piece[0]}/" for piece in (
            fixture.BRIDGE, fixture.LAMP, fixture.CANAL, fixture.GATES, fixture.NOTE_NEW, fixture.NOTE_OLD)])

    def test_a_refusal_stops_the_run_and_a_later_run_goes_on(self):
        page = self.pages_of.pages["/issue/how-to-dig-a-canal/"]
        self.pages_of.pages["/issue/how-to-dig-a-canal/"] = 429
        with self.assertRaises(fetch.Stop):
            self.run_press()
        self.assertEqual(self.server.asked[-1], "/issue/how-to-dig-a-canal/")
        self.assertEqual([i["key"] for i in self.catalog("index")["issues"]], ["26"])
        self.assertEqual(self.report()["how-to-dig-a-canal"]["reason"], "not reached yet")
        self.assertIn("429", json.loads((self.card / archive.REPORT).read_text())["stopped"])
        self.assertEqual(check.check(self.card), [])
        self.pages_of.pages["/issue/how-to-dig-a-canal/"] = page
        kept = (self.card / magazine.NAME / "26" / "01 The price of a bridge.epub").stat().st_mtime_ns
        self.server.asked.clear()
        self.assertEqual(self.run_press().built, 6)
        self.assertEqual(self.server.asked[:3], ["/robots.txt", "/issue/how-to-dig-a-canal/", "/special-issue/"])
        self.assertEqual((self.card / magazine.NAME / "26" / "01 The price of a bridge.epub").stat().st_mtime_ns, kept)
        self.assertEqual(check.check(self.card), [])

    def test_a_picture_that_failed_is_tried_again(self):
        address = next(path for path in self.pages_of.pages if path.startswith("/uploads/"))
        picture = self.pages_of.pages[address]
        self.pages_of.pages[address] = 500
        self.assertEqual(self.run_press().built, 6)
        self.assertIn("HTTP 500", self.report()["the-price-of-a-bridge"]["notes"][0])
        self.pages_of.pages[address] = picture
        self.server.asked.clear()
        self.run_press()
        self.assertEqual(self.server.asked, ["/robots.txt", address])
        self.assertEqual(self.report()["the-price-of-a-bridge"]["notes"], [])
        self.server.asked.clear()
        self.run_press()
        self.assertEqual(self.server.asked, [])
        self.assertEqual(check.check(self.card), [])

    def test_a_picture_that_is_gone_is_not_tried_again(self):
        address = next(path for path in self.pages_of.pages if path.startswith("/uploads/"))
        del self.pages_of.pages[address]
        self.run_press()
        self.server.asked.clear()
        self.run_press()
        self.assertEqual(self.server.asked, [])

    def test_an_interrupted_run_leaves_a_good_card(self):
        with mock.patch.object(epub, "write", side_effect=[None, KeyboardInterrupt]):
            with self.assertRaises(KeyboardInterrupt):
                self.run_press()
        self.assertEqual(self.run_press().built, 6)
        self.assertEqual(check.check(self.card), [])

    def test_a_second_run_asks_for_nothing_but_robots(self):
        self.run_press()
        before = {path: path.read_bytes() for path in self.card.rglob("*") if path.is_file()}
        self.server.asked.clear()
        self.run_press()
        self.assertEqual(self.server.asked, [])
        self.assertEqual({path: path.read_bytes() for path in self.card.rglob("*") if path.is_file()}, before)

    def test_sync_fetches_only_what_is_new(self):
        self.run_press()
        ropes = ("a-knot", "A knot", ["Mia Forge"], "Rope, tied.", "Notes")
        ferry = ("the-last-ferry", "The last ferry", ["Tom Rivet"], "It left early.", "History")
        for seed, piece in enumerate((ropes, ferry), 30):
            self.pages_of.add(piece, fixture.article(piece[1], piece[2], piece[3], fixture.simple(seed), "", "2026-06-01"))
        self.pages_of.pages["/archive/"] = self.pages_of.index(["/issue-27/", "/issue-26/", "/issue-25/"])
        self.pages_of.pages["/issue-27/"] = self.pages_of.collection([ferry])
        self.pages_of.pages["/notes/"] = self.pages_of.collection([ropes, fixture.NOTE_NEW, fixture.NOTE_OLD])
        self.pages_of.relist()
        old = {path: path.read_bytes() for path in self.card.rglob("*.epub")}
        self.server.asked.clear()
        self.assertEqual(self.run_press(fresh=True).built, 8)
        self.assertEqual([path for path in self.server.asked if path.startswith("/issue/")],
                         ["/issue/the-last-ferry/", "/issue/a-knot/"])
        self.assertNotIn("/issue-25/", self.server.asked)
        self.assertFalse([path for path in self.server.asked if path.startswith("/uploads/")])
        self.assertEqual({path: path.read_bytes() for path in old}, old)  # No file changed its name or content.
        self.assertEqual([i["key"] for i in self.catalog("index")["issues"]], ["27", "26", "25", "special", "notes"])
        self.assertEqual({p["shelf"] for p in self.catalog("27")["pieces"]}, {"new"})
        self.assertEqual({p["shelf"] for p in self.catalog("26")["pieces"]}, {"back"})
        self.assertEqual([p["file"] for p in self.catalog("notes")["pieces"]],
                         ["03 A knot.epub", "02 A note on rope.epub", "01 A note on tar.epub"])
        self.assertEqual(check.check(self.card), [])

    def test_the_report_says_why_an_article_is_missing(self):
        self.pages_of.pages["/issue/the-second-lamp/"] = ("text/html", b"<main><h1>The second lamp</h1></main>")
        del self.pages_of.pages["/issue/iron-gates/"]
        self.pages_of.add(("left-behind",), b"")
        self.pages_of.relist()
        work = self.run_press()
        report = self.report()
        self.assertEqual((work.built, work.missing), (4, 3))
        self.assertEqual(report["the-second-lamp"]["reason"], "the page has no text")
        self.assertEqual(report["iron-gates"]["reason"], "HTTP 404")
        self.assertIn("on no issue or notes page", report["left-behind"]["reason"])
        self.assertEqual(json.loads((self.card / archive.REPORT).read_text())["lists_with_problems"],
                         [{"list": f"{self.server.url}/nop/", "reason": "HTTP 404"}])
        self.assertEqual(check.check(self.card), [])

    def test_an_article_that_loses_words_is_not_built(self):
        with mock.patch.object(body.Body, "_list", lambda *args: None):
            self.pages_of.add(fixture.LAMP, fixture.article(*fixture.LAMP[1:4], "<p>One two.</p><ul><li>Three</li></ul>", ""))
            self.run_press()
        entry = self.report()["the-second-lamp"]
        self.assertEqual((entry["status"], entry["page_words"], entry["epub_words"]), ("not built", 3, 2))
        self.assertIn("more than 2% apart", entry["reason"])
        self.assertFalse(list(self.card.rglob("*second lamp*")))

    def test_a_new_redraw_rebuilds_its_article_only(self):
        self.run_press()
        folder = self.folder / "redraws"
        folder.mkdir()
        Image.new("1", (424, 300), 1).save(folder / "the-price-of-a-bridge-1.png")
        for end in (".json", ".second.json"):
            (folder / f"the-price-of-a-bridge-1{end}").write_text('{"axis": [0, 1], "values": {"a": 1}}')
        self.server.asked.clear()
        with mock.patch.object(epub, "write", wraps=epub.write) as write:
            self.run_press()
        self.assertEqual((write.call_count, self.server.asked), (1, []))
        with zipfile.ZipFile(self.card / magazine.NAME / "26" / "01 The price of a bridge.epub") as book:
            self.assertIn(b"Redrawn. Next page: the original.", book.read("text.xhtml"))
        self.assertEqual(check.check(self.card), [])

    def test_a_failed_rebuild_keeps_the_earlier_epub(self):
        self.run_press()
        with mock.patch.object(archive, "MAKE", 2), mock.patch.object(magazine, "article", side_effect=ValueError("no")):
            self.assertEqual(self.run_press().built, 6)
        self.assertIn("kept the earlier EPUB", self.report()["iron-gates"]["reason"])
        self.assertEqual(check.check(self.card), [])

    def test_long_note_lists_are_split(self):
        notes = [(f"note-{n:03d}", f"Note {n}", ["Mia Forge"], "Short.", "Notes") for n in range(70, 0, -1)]
        for piece in notes:
            self.pages_of.add(piece, fixture.article(piece[1], piece[2], piece[3], fixture.simple(int(piece[0][5:]), 70), ""))
        first, second = notes[:40], notes[40:]
        more = self.pages_of.collection(first, '<a class="next" href="/notes/page/2/">Older</a>')
        self.pages_of.pages |= {"/notes/": more, "/notes/page/2/": self.pages_of.collection(second)}
        self.pages_of.pages["/notes-on-progress/"] = self.pages_of.collection([])
        self.run_press()
        self.assertEqual([(i["key"], i["pieces"]) for i in self.catalog("index")["issues"]][-2:],
                         [("notes-2", 10), ("notes", 60)])
        self.assertEqual(self.catalog("notes-2")["pieces"][0]["file"], "10 Note 70.epub")
        self.assertEqual(self.catalog("notes")["pieces"][-1]["file"], "01 Note 1.epub")
        self.assertEqual(check.check(self.card), [])


class Catalogs(Folder):
    def pieces(self, number: int, standfirst: str = "") -> list[dict]:
        return [{"file": f"{n:02d} X.epub", "order": n, "title": "X", "title_stack": [["X", 34]],
                 "standfirst": standfirst, "author": "", "topic": "", "words": 1, "published": "", "added": "2026-01-01",
                 "shelf": "back"} for n in range(1, number + 1)]

    def write(self, *counts: int, standfirst: str = "") -> Path:
        catalog.write(self.folder / "S", [{"key": str(i), "kind": "special", "label": "", "numeral": "",
                                           "pieces": self.pieces(n, standfirst)} for i, n in enumerate(counts)])
        return self.folder / "S" / ".catalog"

    def test_limits(self):
        with self.assertRaisesRegex(ValueError, "more than 60"):
            self.write(61)
        with self.assertRaisesRegex(ValueError, "more than 2000"):
            self.write(*[60] * 34)
        self.write(*[60] * 33)

    def test_a_catalog_never_grows_past_the_limit(self):
        path = self.write(60, standfirst="Zoë counted every single stone again. " * 60) / "0.json"
        self.assertLessEqual(path.stat().st_size, 65536)
        self.assertTrue(json.loads(path.read_text())["pieces"][0]["standfirst"].endswith("…"))

    def test_the_index_is_written_last_and_whole(self):
        names = []
        with mock.patch.object(files.os, "replace", side_effect=lambda a, b: names.append((a.name, b.name))):
            self.write(1, 1)
        self.assertEqual(names, [("0.json.part", "0.json"), ("1.json.part", "1.json"), ("index.json.part", "index.json")])


class Checks(Folder):
    """Every kind of damage has to be found."""

    def setUp(self):
        super().setUp()
        self.path = lesson.build(EXAMPLE, self.card)
        self.catalog = self.card / "Lessons" / ".catalog"
        self.assertEqual(check.check(self.card), [])

    def finds(self, text: str) -> None:
        found = check.check(self.card)
        self.assertTrue(any(text in line for line in found), f"{text} not in {found}")

    def rewrite(self, change) -> None:
        """Rebuild the EPUB with `change` applied to its files."""
        with zipfile.ZipFile(self.path) as book:
            parts = {name: book.read(name) for name in book.namelist()}
        change(parts)
        with zipfile.ZipFile(self.path, "w") as book:
            for name, data in parts.items():
                book.writestr(name, data)

    def replace(self, name: str, old: str, new: str):
        def change(parts):
            self.assertIn(old.encode(), parts[name])
            parts[name] = parts[name].replace(old.encode(), new.encode())
        return change

    def test_an_empty_card(self):
        self.assertEqual(check.check(self.folder / "nothing"), [f"no catalog in {self.folder / 'nothing'}"])

    def test_epubs(self):
        good = self.path.read_bytes()
        changes = {
            "the firmware doesn't know letter-spacing": self.replace("style.css", "p {", "p { letter-spacing: 1px;"),
            "has another title": self.replace("content.opf", "Why ice floats", "Why"),
            "can't be read": self.replace("idea.xhtml", "</p>", ""),
            "words, the catalog says": self.replace("answer.xhtml", "</p>", " more" * 9 + "</p>"),
            "style.css is not both": lambda parts: parts.pop("style.css"),
            "which is not there": self.replace("idea.xhtml", "<h2>", '<h2><a href="#x">1</a>'),
            "extra.txt is not both": lambda parts: parts.update({"extra.txt": b""}),
            "not the opener": self.replace("opener.xhtml", 'class="opener"', 'class="other"'),
            "the first file": lambda parts: parts.update(mimetype=parts.pop("mimetype")),
            "the idea has": self.replace("idea.xhtml", "</p>", " word" * 10 + "</p>"),
        }
        for problem, change in changes.items():
            self.path.write_bytes(good)
            self.rewrite(change)
            self.finds(problem)
        self.path.write_bytes(good[:-100])
        self.finds("can't be read")
        self.path.unlink()
        self.finds("can't be read")

    def test_pictures(self):
        colour, large = io.BytesIO(), io.BytesIO()
        Image.new("RGB", (424, 10)).save(colour, "JPEG", progressive=True)
        Image.new("L", (600, 10)).save(large, "PNG")
        for data, problem in ((colour.getvalue(), "progressive"), (colour.getvalue(), "not gray"),
                              (large.getvalue(), "is really a PNG"), (large.getvalue(), "600x10"), (b"x", "can't be read")):
            self.assertTrue(any(problem in line for line in check._picture(data, "JPEG")), problem)

    def test_catalogs(self):
        path = self.catalog / "all.json"
        good = path.read_text()
        for old, new, problem in (('"order":1', '"order":2', "doesn't start with its order"), ('"words":', '"wrds":', "fields"),
                                  ('"version":2', '"version":1', "version"), ('"order":1', '"order":"1"', "not a int"),
                                  ('"shelf":"new"', '"shelf":"lost"', "shelf"), ("[[", "[[[", "can't be read"),
                                  ('["Why', '["Wry', "spell the title"), ('"added":"2', '"added":"x', "not a date")):
            self.assertIn(old, good)
            path.write_text(good.replace(old, new))
            self.finds(problem)
        path.write_text(good)
        (self.card / "Lessons" / "stray.epub").write_bytes(b"")
        self.finds("stray.epub is in no catalog")
        (self.catalog / "index.json").write_text("[]")
        self.finds("index.json can't be read")


class Lessons(Folder):
    def lesson(self, change=lambda text: text) -> Path:
        path = self.folder / "lesson.md"
        path.write_text(change(EXAMPLE.read_text()))
        return path

    def test_the_example(self):
        path = lesson.build(EXAMPLE, self.card)
        self.assertEqual(path, self.card / "Lessons" / "01 Why ice floats.epub")
        with zipfile.ZipFile(path) as book:
            nav = lxml.etree.fromstring(book.read("nav.xhtml"))
            question = words.plain(lxml.etree.fromstring(book.read("question.xhtml")).find("{*}body"))
        self.assertEqual([a.text for a in nav.iter("{*}a")], ["Why ice floats", *lesson.SECTIONS])
        self.assertTrue(question.startswith("Question A pond cools slowly"))
        self.assertTrue(question.endswith("for a long time?"))
        self.assertEqual(check.check(self.card), [])

    def test_rules(self):
        for change, problem in ((lambda t: t.replace("## Example", "word " * 40 + "\n\n## Example"), "at most 90"),
                                (lambda t: t.replace("## Question", "## Quiz"), "in this order"),
                                (lambda t: t.replace("## Answer\n", "## Answer\n\n## What to keep\n"), "twice"),
                                (lambda t: t.replace("# Why", "Why", 1), "starts with its title"),
                                (lambda t: t.partition("- Water")[0], "What to keep is empty"),
                                (lambda t: t.replace("## Idea", "One more.\n\n## Idea"), "one paragraph"),
                                (lambda t: t + "\n# Another\n", "one title"),
                                (lambda t: t + "\n![Gone](gone.jpg)\n", "left out"),
                                (lambda t: t + "\n![Far](https://x.example/a.jpg)\n", "files beside it")):
            with self.assertRaisesRegex(ValueError, problem):
                lesson.build(self.lesson(change), self.card)
        self.assertFalse((self.card / "Lessons").exists())

    def test_ninety_words_are_allowed(self):
        head, _, rest = EXAMPLE.read_text().partition("## Idea")
        for number, fine in ((90, True), (91, False)):
            path = self.lesson(lambda _: f"{head}## Idea\n\n{'word ' * number}\n\n## Example{rest.partition('## Example')[2]}")
            if fine:
                lesson.read(path)
            else:
                self.assertRaises(ValueError, lesson.read, path)

    def test_a_lesson_keeps_its_number_and_day(self):
        lesson.build(EXAMPLE, self.card)
        lesson.build(self.lesson(lambda t: t.replace("Why ice floats", "Why ice sinks")), self.card)
        with mock.patch.object(lesson, "date") as day:
            day.today.return_value.isoformat.return_value = "2030-01-01"
            path = lesson.build(self.lesson(lambda t: t.replace("keeps the fish", "keeps all the fish")), self.card)
        self.assertEqual(path.name, "01 Why ice floats.epub")
        pieces = json.loads((self.card / "Lessons" / ".catalog" / "all.json").read_text())["pieces"]
        self.assertEqual([p["file"] for p in pieces], ["01 Why ice floats.epub", "02 Why ice sinks.epub"])
        self.assertNotEqual(pieces[0]["added"], "2030-01-01")
        self.assertIn("all the fish", pieces[0]["standfirst"])
        self.assertEqual(check.check(self.card), [])

    def test_a_picture_beside_the_file(self):
        (self.folder / "a pond.jpg").write_bytes(fixture.picture(900, 600))
        path = lesson.build(self.lesson(lambda t: t + "\n![A pond](<a pond.jpg>)\n"), self.card)
        with zipfile.ZipFile(path) as book:
            self.assertIn("images/01.jpg", book.namelist())
        self.assertEqual(check.check(self.card), [])


class Loading(Folder):
    def setUp(self):
        super().setUp()
        lesson.build(EXAMPLE, self.card)
        self.said: list[str] = []

    def test_usb(self):
        reader = self.folder / "reader"
        self.assertRaises(load.LoadError, load.usb, self.card, reader, self.said.append)
        reader.mkdir()
        (reader / "Lessons").mkdir()
        (reader / "Lessons" / "mine.epub").write_bytes(b"mine")
        load.usb(self.card, reader, self.said.append)
        self.assertEqual((reader / "Lessons" / "mine.epub").read_bytes(), b"mine")
        self.assertEqual(self.said[-2], "Lessons/.catalog/index.json")
        for path in self.card.rglob("*"):
            self.assertTrue((reader / path.relative_to(self.card)).exists(), path)
        load.usb(self.card, reader, self.said.append)
        self.assertTrue(self.said[-1].startswith("0 files copied"))
        self.assertRaises(load.LoadError, load.usb, self.card, self.card, self.said.append)

    def reader(self, catalog_folder: bool) -> tuple[fixture.Reader, str]:
        root = self.folder / "reader"
        (root / "Lessons" / ".catalog" if catalog_folder else root).mkdir(parents=True)
        reader = fixture.Reader(root)
        self.addCleanup(reader.close)
        return reader, reader.host

    def test_wifi(self):
        reader, host = self.reader(catalog_folder=True)
        load.wifi(self.card, host, self.said.append)
        sent = [path.relative_to(self.card).as_posix() for path in (self.card / "Lessons").rglob("*") if path.is_file()]
        for path in sent:
            self.assertEqual((reader.root / path).read_bytes(), (self.card / path).read_bytes())
        self.assertEqual(reader.uploads[-1], "/Lessons/.catalog/index.json")
        load.wifi(self.card, host, self.said.append)
        self.assertEqual(reader.uploads.count("/Lessons/01 Why ice floats.epub"), 1)  # Its place is not forgotten.
        self.assertIn("0 books sent, 1 were already there", self.said[-1])

    def test_wifi_makes_folders_but_can_not_make_the_catalog_folder(self):
        reader, host = self.reader(catalog_folder=False)
        with self.assertRaisesRegex(load.LoadError, "Load once over USB"):
            load.wifi(self.card, host, self.said.append)
        self.assertEqual(reader.uploads, [])
        (reader.root / "Lessons" / ".catalog").mkdir()
        load.wifi(self.card, host, self.said.append)
        self.assertTrue((reader.root / "Lessons" / ".catalog" / "index.json").exists())

    def test_wifi_says_what_the_reader_said(self):
        reader, host = self.reader(catalog_folder=True)
        reader.full = True
        with self.assertRaisesRegex(load.LoadError, "disk may be full"):
            load.wifi(self.card, host, self.said.append)
        reader.close()
        with self.assertRaisesRegex(load.LoadError, "file transfer open"):
            load.wifi(self.card, host, self.said.append)


class Commands(Folder):
    def press(self, *args: str) -> tuple[object, str]:
        out = io.StringIO()
        with mock.patch("sys.stdout", out):
            try:
                main.run(main.arguments([*args, "--card", str(self.card)]))
            except SystemExit as end:
                return end.code, out.getvalue()
        return 0, out.getvalue()

    def test_lesson_check_and_load(self):
        self.assertEqual(self.press("lesson", str(EXAMPLE))[0], 0)
        self.assertEqual(self.press("check"), (0, "Everything is in order.\n"))
        (self.folder / "usb").mkdir()
        self.assertEqual(self.press("load", "--usb", str(self.folder / "usb"))[0], 0)
        (self.card / "Lessons" / "01 Why ice floats.epub").write_bytes(b"")
        self.assertIn("1 problems", self.press("check")[0])
        self.assertIn("1 problems", self.press("load", "--usb", str(self.folder / "usb"))[0])

    def test_archive_stops_with_a_sentence(self):
        server = self.serve({"/robots.txt": 403})
        with mock.patch.object(magazine, "SITE", server.url), mock.patch.object(fetch, "PAUSE", 0):
            code, _ = self.press("archive", "--cache", str(self.folder / "cache"))
        self.assertTrue(code.startswith("Stopped. "))
        self.assertEqual(server.asked, ["/robots.txt"])

    def test_fonts_are_needed(self):
        shutil.rmtree(self.card / ".fonts")
        self.assertIn("press fonts first", self.press("lesson", str(EXAMPLE))[0])

    def test_it_runs_from_tools(self):
        done = subprocess.run([sys.executable, "-m", "press", "--help"], cwd=ROOT / "tools", capture_output=True, text=True)
        self.assertIn("archive", done.stdout)

    def test_the_folders_are_ignored_by_git(self):
        for path in (main.CARD / "press-report.json", main.CARD / magazine.NAME / "26" / "x.epub", main.CACHE / "x.body"):
            done = subprocess.run(["git", "check-ignore", "-q", str(path)], cwd=ROOT)
            self.assertEqual(done.returncode, 0, path)


if __name__ == "__main__":
    unittest.main()
