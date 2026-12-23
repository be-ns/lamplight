"""A small invented magazine on a local server, for the tests of tools/press.

The shape of the pages follows the description of worksinprogress.co; every sentence is made up.
"""

import email
import io
import json
import random
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from PIL import Image, ImageDraw

SUBJECTS = "the harbor master,a patient mason,every lamp keeper,the northern canal,an old ledger,the second bridge".split(",")
VERBS = "carried,measured,repaired,counted,lifted,forgot,painted,rebuilt".split(",")
OBJECTS = "forty barrels of lime,the ferry timetable,a row of iron gates,three winters of rent,the clay road".split(",")
ENDS = "before the tide turned,without asking the guild,at half the usual cost,while the town slept,by hand".split(",")

WIDE_TABLE = [["Year", "Bridges", "Masons", "Cost in pounds", "Barrels", "Remarks"],
              ["1871", "3", "120", "14,000", "410", "Wet spring"],
              ["1872", "5", "180", "19,500", "655", "The north pier sank twice"],
              ["1873", "4", "175", "17,250", "590", ""]]


def prose(seed: int, words: int) -> str:
    """Sentences nobody wrote, always the same for the same seed."""
    pick, out = random.Random(seed), []
    while len(" ".join(out).split()) < words:
        line = " ".join([pick.choice(SUBJECTS), pick.choice(VERBS), pick.choice(OBJECTS), pick.choice(ENDS)])
        out.append(line[0].upper() + line[1:] + ".")
    return " ".join(out)


def picture(width: int, height: int, kind: str = "JPEG", mode: str = "RGB") -> bytes:
    """A photograph: a sky that gets darker, and piers. As RGBA the sky is see-through."""
    sky = Image.linear_gradient("L").resize((width, height)).convert(mode)
    image = sky if mode != "RGBA" else Image.new(mode, (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    for i in range(12):
        shade = 40 + i * 15
        fill = (shade, shade, 255 - shade, 255)[: len(image.getbands())]
        draw.rectangle((width * i // 14, height * i // 14, width * (i + 1) // 14, height), fill=fill)
    out = io.BytesIO()
    image.save(out, kind)
    return out.getvalue()


def chart(width: int, height: int, margin: int = 0) -> bytes:
    """A drawing on paper that isn't quite white, with a pale gray line and empty margins."""
    image = Image.new("L", (width, height), 249)
    draw = ImageDraw.Draw(image)
    draw.rectangle((margin, margin, width - margin - 1, height - margin - 1), outline=0, width=6)
    draw.line((margin, height // 2, width - margin, height // 2), fill=190, width=9)
    out = io.BytesIO()
    image.save(out, "PNG")
    return out.getvalue()


def card(slug: str, title: str, authors: list[str], standfirst: str, topic: str) -> str:
    names = " &amp; ".join(f'<a href="/our-authors/{n.lower().replace(" ", "-")}/">{n}</a>' for n in authors)
    return f"""<article class="card"><a href="/issue/{slug}/"><img src="/uploads/{slug}.jpg" alt=""></a>
<h3><a href="/issue/{slug}/">{title}</a></h3><p class="byline">Words by {names}</p>
<p>{standfirst}</p><a href="/topic/{topic.lower()}/">{topic}</a></article>"""


def html(title: str, body: str, head: str = "") -> bytes:
    return f"""<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><title>{title} - Works in Progress</title>
{head}<style>p {{ color: red }}</style></head><body><nav><a href="/archive/">Archive</a><a href="/notes/">Notes</a></nav>
{body}<footer><p>Footer words that are not in the article.</p></footer></body></html>""".encode()


def article(title: str, authors: list[str], standfirst: str, body: str, bio: str, day: str = "2026-03-05") -> bytes:
    """An article page with everything around the text that has to go."""
    names = ", ".join(f'<a href="/our-authors/{n.lower().replace(" ", "-")}/">{n}</a>' for n in authors)
    data = f'<script type="application/ld+json">{{"@graph":[{{"datePublished":"{day}T09:00:00+00:00"}}]}}</script>'
    return html(title, f"""<main><div class="header-advert"><p>Buy a subscription to the printed magazine now</p></div>
<header><a href="/issue-26/">Issue 26</a><h1>{title}</h1><p class="standfirst">{standfirst}</p>
<div class="meta"><span>Words by</span> {names}</div><time datetime="{day}">5th March 2026</time><span>12 minute read</span>
</header><div class="content"><div class="text">{body}
<div class="post-share"><span>Share this</span><a href="https://social.example/share">Post it</a></div>
</div></div>
<section class="author-bio"><p>{bio}</p></section>
<div><h4>Get our newsletter</h4><p>New work every month.</p><form><input type="email"><button>Go</button></form></div>
<div class="related"><h2>More like this</h2>{card("the-second-lamp", "The second lamp", ["Ada Quill"], "A lamp.", "History")}</div>
</main>""", data)


def simple(seed: int, words: int = 700) -> str:
    return "\n".join(f"<p>{prose(seed * 100 + i, 70)}</p>" for i in range(max(1, words // 70)))


FULL = f"""<p>{prose(1, 60)} See <a href="https://ledger.example/lime?utm_source=x&amp;year=1871">the lime ledger</a>.</p>
<p>{prose(2, 80)}<sup><a href="#fn1" id="ref1">1</a></sup> It was <em>very</em> late &amp; <strong>very</strong> cold.</p>
<blockquote></blockquote>
<figure><img src="/uploads/pier.jpg" srcset="/uploads/pier-300.jpg 300w, /uploads/pier.jpg 1400w" alt="A pier">
<figcaption>The north pier in fog. <span class="credit">Picture by <a href="https://photos.example/pier">A. Lens</a></span></figcaption></figure>
<h2>What the masons knew</h2>
<p>{prose(3, 90)}</p>
<p><img src="data:image/gif;base64,R0" data-src="/uploads/panorama.png" alt="The whole river"></p>
<p>{prose(4, 70)}</p>
<ul><li><p>First, a rope.</p></li><li>Second, a <em>longer</em> rope.<ol><li>Of hemp.</li></ol></li></ul>
<blockquote><p>Nobody counts the stones twice.</p><cite>A mason</cite></blockquote>
<table><thead><tr><th>Year</th><th>Bridges</th></tr></thead><tbody><tr><td>1871</td><td>3</td></tr><tr><td>1872</td><td>5</td></tr></tbody></table>
<h3>Counting the barrels</h3>
<p>{prose(5, 120)}</p>
<figure class="wp-block-table"><table><thead><tr>{"".join(f"<th>{c}</th>" for c in WIDE_TABLE[0])}</tr></thead>
<tbody>{"".join("<tr>" + "".join(f"<td>{c}</td>" for c in row) + "</tr>" for row in WIDE_TABLE[1:])}</tbody></table>
<figcaption>Three years of barrels.</figcaption></figure>
<p>{prose(6, 150)} The <a href="https://ledger.example/lime?utm_source=x&amp;year=1871">ledger</a> agrees.</p>
<iframe src="https://www.youtube.com/embed/abc_123?start=30" title="A tour of the pier"></iframe>
<video src="/uploads/tide.mp4" title="The tide">Your browser can't play this.</video>
<p>{prose(7, 200)}</p>
<ol class="notes"><li id="fn1">The ledger was found in a hat box. <a href="#ref1">↩</a></li></ol>"""

# The skeleton of a real article page, read in December 2026.
SITE_ARTICLE = f"""<html><head><title>The price of a bridge</title></head><body><main class="site-main"><div class="single-article">
<section class="single-article__hero"><img src="/uploads/pier.jpg" alt=""></section>
<header class="article-header"><div class="label-name-underline"><div>Words by</div>
<div><a class="author-link" href="/our-authors/ada-quill/">Ada Quill</a> &amp; <a class="author-link" href="/our-authors/tom-rivet/">Tom Rivet</a></div></div>
<h1 class="article-header__head-title">The price of a bridge</h1><div class="article-header__head-date">12th October 2026</div>
<div class="article-header__head-social-media"><a class="social-icons__copy" href="#"><svg></svg></a></div>
<button class="article-header__head-translate">Translate</button><div class="article-header__head-reading-time">Mins</div></header>
<section class="single-article__content-grid"><aside class="single-article__toc"></aside><article class="single-article__article">
<div data-article-content><div class="single-article__article-content"><p>{prose(1, 60)}</p>
<p>It cost twice.<sup class="article-reference" id="ref-1"><button data-jump-to="reference-item-1">1</button></sup> It was cold.</p>
<section class="newsletter-signup newsletter-signup--article"><h3>The newsletter</h3><p>New articles.</p><form><input></form></section>
<h3><strong>What it cost</strong></h3><p>{prose(2, 60)}<sup class="article-reference"><button data-jump-to="reference-item-9">I</button></sup></p>
<figure class="wp-block-image"><img src="/uploads/pier.jpg" alt=""><figcaption><div class="wp-block-image__caption-grid">
<div class="wp-block-image__caption-grid-col">The old <em>pier</em>&nbsp;
</div><div class="wp-block-image__caption-grid-col"><div class="wp-block-image__caption-grid-col-title">Image</div>
<div class="wp-block-image__caption-grid-col-caption">The pier. Town archive.</div></div></div></figcaption></figure>
<h4>In lime</h4><p>{prose(3, 60)}</p></div></div></article>
<aside class="single-article__reference-column"><div class="single-article__media"><a class="single-article__media-audio" href="https://sound.example/">Listen</a>
<astro-island component-url="/_astro/Translate.cJ-t.js"><div><button>Translate</button></div></astro-island></div>
<astro-island component-url="/_astro/TextSelectionShare.44wz.js"><div><p>Share this quote</p><ul><li>placeholder</li></ul></div></astro-island>
<a class="magazine-cta-inline" href="/print/"><img src="/print.png"><div>Get the print magazine</div></a>
<div class="single-article__references"><div class="single-article__references-item reference" id="reference-item-1">
<button class="reference__index reference__index--link" data-jump-to="ref-1">1</button><div class="reference__index reference__index--text">1</div>
<div class="reference__text"><p>By <em>two</em> clerks.</p></div></div>
<div class="single-article__references-item reference" id="reference-item-2"><button class="reference__index">2</button>
<div class="reference__text"><p>Nobody links here.</p></div></div></div></aside></section>
<section class="single-article__article-footer"><svg></svg><div class="single-article__article-footer-footnote">
<p><strong>Ada Quill</strong> is a clerk.</p><p><strong>Tom Rivet</strong> digs.</p><p>Illustration by <strong>Mia Forge</strong>.</p></div>
<div class="single-article__article-footer-endnotes-title"><span>Endnotes</span></div><div class="single-article__article-endnotes">
<div class="single-article__article-endnotes-note"><div class="single-article__article-endnotes-note-number">I</div>
<div class="single-article__article-endnotes-note-number">Correction: it was three.</div></div></div></section>
<section class="single-article__related-articles"><article class="article-card"></article></section></div></main></body></html>"""

BRIDGE = ("the-price-of-a-bridge", "The price of a bridge", ["Ada Quill", "Tom Rivet"],
          "Why a town paid for the same stones three times.", "History")
LAMP = ("the-second-lamp", "The second lamp", ["Ada Quill"], "How one light made a harbor safe.", "Technology")
CANAL = ("how-to-dig-a-canal", "How to dig a canal", ["Tom Rivet"], "Start with the water.", "Building")
GATES = ("iron-gates", "Iron gates", ["Mia Forge"], "A short history of closing things.", "History")
NOTE_NEW = ("a-note-on-rope", "A note on rope", ["Mia Forge"], "Rope is older than string.", "Notes")
NOTE_OLD = ("a-note-on-tar", "A note on tar", ["Mia Forge"], "Tar keeps water out.", "Notes")


class Magazine:
    """The pages by path. Tests change them to see what press does."""

    def __init__(self):
        bio = "Ada Quill is a clerk who lives by the river."
        self.pages = {
            "/robots.txt": ("text/plain", b"User-agent: *\nDisallow: /private/\nCrawl-delay: 0\n"),
            "/archive/": self.index(["/issue-26/", "/issue-25/", "/special-issue/"]),
            "/issues-sitemap.xml": self.sitemap(["/issue-26/", "/issue-25/"]),
            "/issue-26/": self.collection([BRIDGE, LAMP], extra="""<article><h3><a href="/issue/works-in-progress/">
                Meet Viktor</a></h3><p>Our mascot.</p></article>"""),
            "/issue-25/": self.collection([CANAL]),
            "/special-issue/": self.collection([GATES]),
            "/notes/": self.collection([NOTE_NEW, NOTE_OLD]),
            "/notes-on-progress/": self.collection([NOTE_OLD]),
            "/uploads/pier.jpg": ("image/jpeg", picture(1400, 1000)),
            "/uploads/panorama.png": ("image/jpeg", picture(1600, 500, "PNG", "RGBA")),
        }
        self.add(BRIDGE, article(BRIDGE[1], BRIDGE[2], BRIDGE[3], FULL, bio))
        for seed, piece in enumerate([LAMP, CANAL, GATES, NOTE_NEW, NOTE_OLD], 10):
            self.add(piece, article(piece[1], piece[2], piece[3], simple(seed, 350 if "note" in piece[0] else 900),
                                    f"{piece[2][0]} writes about harbors.", "2025-11-20"))
        self.relist()

    def add(self, piece: tuple, page: bytes) -> None:
        self.pages[f"/issue/{piece[0]}/"] = ("text/html; charset=UTF-8", page)

    def relist(self) -> None:
        """The post sitemap names every article, and three pages that are not articles."""
        others = ["/issue/how-to-write-for-works-in-progress/", "/issue/editor-role/", "/issue/works-in-progress/"]
        self.pages["/post-sitemap.xml"] = self.sitemap([p for p in self.pages if p.startswith("/issue/")] + others)

    @staticmethod
    def index(paths: list[str]) -> tuple[str, bytes]:
        return "text/html", html("Archive", "<main>" + "".join(f'<a href="{p}">{p}</a>' for p in paths) + "</main>")

    @staticmethod
    def collection(pieces: list[tuple], extra: str = "") -> tuple[str, bytes]:
        return "text/html", html("Issue", "<main>" + "".join(card(*p) for p in pieces) + extra + "</main>")

    @staticmethod
    def sitemap(paths: list[str]) -> tuple[str, bytes]:
        rows = "".join(f"<url><loc>https://worksinprogress.co{p}</loc><image:image><image:loc>https://worksinprogress.co"
                       f"/issue/not-a-page/</image:loc></image:image></url>" for p in paths)
        return "text/xml", ('<?xml version="1.0"?><urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9" '
                            f'xmlns:image="http://www.google.com/schemas/sitemap-image/1.1">{rows}</urlset>').encode()


class Server:
    """Serves a dict of path to (type, body) or a status number, and remembers what was asked."""

    def __init__(self, pages: dict):
        self.pages, self.asked, self.agents = pages, [], set()
        outer = self

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):
                outer.asked.append(self.path)
                outer.agents.add(self.headers["User-Agent"])
                answer = outer.pages.get(self.path, 404)
                if isinstance(answer, int):
                    self.send_response(answer)
                    self.end_headers()
                elif answer[0] == "location":
                    self.send_response(302)
                    self.send_header("Location", answer[1])
                    self.end_headers()
                else:
                    self.send_response(200)
                    self.send_header("Content-Type", answer[0])
                    data = answer[1].replace(b"https://worksinprogress.co", outer.url.encode())
                    self.send_header("Content-Length", str(len(data)))
                    self.end_headers()
                    self.wfile.write(data)

            def log_message(self, *args):
                pass

        self.server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.url = f"http://127.0.0.1:{self.server.server_port}"
        threading.Thread(target=self.server.serve_forever, args=(0.01,), daemon=True).start()

    def close(self) -> None:
        self.server.shutdown()
        self.server.server_close()


def fonts(card: Path) -> None:
    """Fonts of plain boxes, each letter another height, in the places where press looks for the real ones."""
    letters = [chr(c) for c in range(32, 127)] + list("éø£“”‘’·–…²√×•→")
    names = [".notdef"] + [f"u{ord(c):04X}" for c in letters]

    def box(height: int):
        pen = TTGlyphPen(None)
        pen.moveTo((80, 0))
        for point in ((80, height), (420, height), (420, 0)):
            pen.lineTo(point)
        pen.closePath()
        return pen.glyph()

    build = FontBuilder(1000, isTTF=True)
    build.setupGlyphOrder(names)
    build.setupCharacterMap({ord(c): f"u{ord(c):04X}" for c in letters})
    build.setupGlyf({name: box(640 - i) for i, name in enumerate(names)})
    build.setupHorizontalMetrics({name: (500, 80) for name in names})
    build.setupHorizontalHeader(ascent=1016, descent=-345)
    build.setupNameTable({"familyName": "Boxes", "styleName": "Regular"})
    build.setupOS2()
    build.setupPost()
    for name in ("LamplightDisplay/LamplightDisplay-Regular", "LamplightDay/LamplightDay-Regular",
                 "LamplightDay/LamplightDay-Bold", "LamplightDay/LamplightDay-Italic",
                 "LamplightDay/LamplightDay-BoldItalic", "LamplightNight/LamplightNight-Regular"):
        path = card / ".fonts" / f"{name}.ttf"
        path.parent.mkdir(parents=True, exist_ok=True)
        build.save(path)


class Reader:
    """The parts of the reader's web server that press uses, with the answers of CrossPointWebServer.cpp."""

    def __init__(self, root: Path):
        self.root, self.uploads, self.downloads, self.full = root, [], [], False
        outer = self

        class Handler(BaseHTTPRequestHandler):
            def answer(self, status: int, body: str | bytes) -> None:
                data = body if isinstance(body, bytes) else body.encode()
                self.send_response(status)
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

            def query(self) -> dict:
                return {name: values[0] for name, values in parse_qs(urlsplit(self.path).query).items()}

            def do_GET(self):
                folder = outer.root / self.query()["path"].strip("/")
                if self.path.startswith("/download?"):
                    outer.downloads.append(self.query()["path"])
                    if not folder.is_file():
                        return self.answer(404, "Item not found")
                    return self.answer(200, folder.read_bytes())
                items = [{"name": p.name, "size": 0 if p.is_dir() else p.stat().st_size, "isDirectory": p.is_dir(),
                          "isEpub": p.suffix == ".epub"} for p in folder.glob("*") if not p.name.startswith(".")]
                self.answer(200, json.dumps(items))

            def do_POST(self):
                data = self.rfile.read(int(self.headers["Content-Length"]))
                if self.path == "/mkdir":
                    form = {name: values[0] for name, values in parse_qs(data.decode()).items()}
                    if form["name"].startswith("."):
                        return self.answer(403, "Cannot create protected item")
                    folder = outer.root / form["path"].strip("/") / form["name"]
                    if folder.exists():
                        return self.answer(400, "Folder already exists")
                    folder.mkdir()
                    return self.answer(200, "Folder created")
                message = email.message_from_bytes(f"Content-Type: {self.headers['Content-Type']}\r\n\r\n".encode() + data)
                part = message.get_payload()[0]
                folder = outer.root / self.query()["path"].strip("/")
                if part.get_param("name", header="content-disposition") != "file" or not folder.is_dir():
                    return self.answer(400, "Failed to create file on SD card")
                if outer.full:
                    return self.answer(400, "Write error - disk may be full")
                path = folder / part.get_filename()
                if path.exists() and self.query().get("overwrite") != "1":
                    return self.answer(400, "File already exists")
                path.write_bytes(part.get_payload(decode=True))
                outer.uploads.append("/" + path.relative_to(outer.root).as_posix())
                return self.answer(200, f"File uploaded successfully: {path.name}")

            def log_message(self, *args):
                pass

        self.server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.host = f"127.0.0.1:{self.server.server_port}"
        threading.Thread(target=self.server.serve_forever, args=(0.01,), daemon=True).start()

    def close(self) -> None:
        self.server.shutdown()
        self.server.server_close()
