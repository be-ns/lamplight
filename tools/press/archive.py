"""The magazine: from its lists to EPUBs and catalogs on the card, newest issue first."""

import hashlib
import re
from collections.abc import Callable
from datetime import date
from html import escape
from pathlib import Path
from urllib.parse import urlsplit

import lxml.etree

from . import catalog, epub, files, magazine, opener
from .body import Body, words_in
from .catalog import ISSUE_PIECES
from .fetch import Fetcher, Missing, Stop
from .pictures import Pictures, lacking
from .words import file_name, length, plain, within

MAKE = 5  # Raise this when the EPUBs change, so all of them are built again.
REPORT = "press-report.json"


class Archive:
    def __init__(self, card: Path, fetcher: Fetcher, redraws: Path, say: Callable[[str], None] = print):
        self.card, self.fetcher, self.redraws, self.say = card, fetcher, redraws, say
        self.fonts = card / ".fonts"
        self.faces = opener.Faces(self.fonts)
        report = files.read_json(card / REPORT)
        # By address. Articles without a collection are looked at again on every run.
        self.articles = {entry["url"]: entry for entry in (report or {}).get("articles", []) if entry["set"]}
        self.fresh = False
        self.lists: list[dict] = []
        self.stopped = ""
        if report is None:
            self._recall()

    def _recall(self) -> None:
        """Without a report, the EPUBs and catalogs on the card still say which number each article has."""
        source, pieces = self.card / magazine.NAME, {}
        for path in files.in_order(source)[1]:
            pieces |= {(path.stem, piece["file"]): piece for piece in (files.read_json(path) or {}).get("pieces", [])}
        for path in files.in_order(source)[0]:
            folder = re.fullmatch(r"(\d+|[a-z-]*[a-z])(?:-(\d+))?", path.parent.name)
            order = re.match(r"\d+", path.name)
            try:
                facts, _ = epub.read(path)
            except ValueError as error:
                self._problem(str(path), str(error))
                continue
            if not (folder and order and "source" in facts):
                continue
            entry = {"url": facts["source"], "title": facts.get("title", ""), "set": folder[1],
                     "number": (int(folder[2] or 1) - 1) * ISSUE_PIECES + int(order[0]), "status": "not built",
                     "reason": "not reached yet", "file": path.relative_to(self.card).as_posix()}
            piece = pieces.get((path.parent.name, path.name))
            if piece:  # An empty stamp has it built again, and until then it stays on its shelf.
                entry |= {"status": "built", "reason": "", "stamp": "", "again": False, "piece": piece, "notes": [],
                          "left_out": [], "page_words": piece["words"], "epub_words": piece["words"]}
            self.articles[facts["source"]] = entry

    def run(self, fresh: bool) -> None:
        """Build everything that is missing. `fresh` asks the site again for the lists that can grow."""
        self.fresh = fresh
        try:
            addresses = self._addresses(fresh)
            for i, where in enumerate(magazine.collections(addresses)):
                self._collection(where, fresh and (where.kind != "issue" or i < 2))
            self._unplaced(addresses)
        except Stop as stop:
            self.stopped = str(stop)
            raise
        finally:
            self._save()
            self._catalogs()

    def _addresses(self, fresh: bool) -> list[str]:
        """Every address on the archive page and in the two sitemaps."""
        found = []
        for path in magazine.LISTS:
            try:
                page = self.fetcher.get(magazine.SITE + path, fresh)
                found += magazine.sitemap(page) if path.endswith(".xml") else magazine.links(page)
            except (Missing, ValueError) as error:
                self._problem(path, str(error))
        return found

    def _collection(self, where: magazine.Collection, fresh: bool) -> None:
        address, complete = where.url, False
        try:
            while address:
                page = self.fetcher.get(address, fresh)
                found = magazine.listed(page, lambda title: self._problem(page.url, f"not an article: {title}"))
                known = {piece.url for piece in where.pieces}
                new = [piece for piece in found if piece.url not in known]
                where.pieces += new
                address = magazine.next_page(page) if new else ""  # A list that repeats itself has no end.
            complete = True
            if not where.pieces:
                self._problem(where.url, "no articles found on the page")
        except (Missing, ValueError) as error:
            self._problem(address, str(error))
        self._number(where, complete)
        for piece in where.pieces:
            entry = self.articles[piece.url]
            if entry["set"] == where.key and not self._done(entry):
                self._build(piece, where, entry)
                self._save()

    def _number(self, where: magazine.Collection, complete: bool) -> None:
        """New pieces get the next numbers. A piece keeps its number: it is part of the file's name.

        Notes are listed from the newest, and new ones keep coming, so they are counted from the oldest.
        New pieces of a list that couldn't be read to its end wait, because their place isn't known.
        """
        last = max((entry["number"] for entry in self.articles.values() if entry["set"] == where.key), default=0)
        for piece in reversed(where.pieces) if where.kind == "notes" else where.pieces:
            if piece.url not in self.articles and not complete:
                self.articles[piece.url] = {"url": piece.url, "title": piece.title, "set": "", "number": 0,
                                            "status": "not built",
                                            "reason": f"the list {where.label} could not be read to its end"}
            elif piece.url not in self.articles:
                last += 1
                self.articles[piece.url] = {"url": piece.url, "title": piece.title, "set": where.key, "number": last,
                                            "status": "not built", "reason": "not reached yet"}

    def _stamp(self, entry: dict) -> str:
        """Changes when press or one of the article's redraws does."""
        stamp = hashlib.sha256(str(MAKE).encode())
        for path in sorted(self.redraws.glob(f"{magazine.slug(entry['url'])}-*")):
            stamp.update(path.name.encode() + path.read_bytes())
        return stamp.hexdigest()[:16]

    def _done(self, entry: dict) -> bool:
        """Built, and no picture failed for a reason that may have passed."""
        return (entry["status"] == "built" and not entry["again"] and entry["stamp"] == self._stamp(entry)
                and (self.card / entry["file"]).exists())

    def _build(self, piece: magazine.Listed, where: magazine.Collection, entry: dict) -> None:
        """Build one article, or note why it can't be. An earlier EPUB stays if a new one fails."""
        before = dict(entry)
        try:
            self._make(piece, where, entry)
        except (Missing, ValueError, lxml.etree.XMLSyntaxError, RecursionError) as error:
            entry |= {"reason": str(error), "gone": isinstance(error, Missing) and error.final}
            if before["status"] == "built":
                entry.clear()
                entry |= before | {"reason": f"kept the earlier EPUB: {error}"}
        reason = f", {entry['reason']}" if entry["reason"] else ""
        self.say(f"{where.label}: {piece.title}: {entry['status']}{reason}")

    def _make(self, piece: magazine.Listed, where: magazine.Collection, entry: dict) -> None:
        page = self.fetcher.get(piece.url, self.fresh and entry.get("gone", False))
        entry.pop("gone", None)
        found = magazine.article(page, piece)
        failed = []

        def load(address: str) -> bytes:
            try:
                return self.fetcher.get(address).body
            except Missing as error:
                failed.extend([] if error.final else [address])
                raise

        pictures = Pictures(load, magazine.slug(piece.url), self.fonts, self.redraws)
        body = Body(found.text, page.url, pictures, found.record)
        document = lxml.etree.fromstring(epub.XHTML.format(title="", body=body.markup).encode())
        words, strange = words_in(document), lacking(plain(document), pictures.body_font)
        notes = found.record.notes + pictures.notes
        if strange:
            notes.append(f"the reader's font doesn't have {strange}")
        entry |= {"page_words": found.words, "epub_words": words, "pictures": pictures.seen,
                  "left_out": found.record.left_out, "notes": notes}
        if not within(words, found.words):
            raise ValueError(f"the page has {found.words} words and the EPUB {words}, more than 2% apart")
        if not found.authors:
            found.authors = [magazine.NAME]
            notes.append("no author found")

        part, order = divmod(entry["number"] - 1, ISSUE_PIECES)
        key = where.key + (f"-{part + 1}" if part else "")
        byline = " and ".join(filter(None, [", ".join(found.authors[:-1]), found.authors[-1]]))
        front = opener.Opener(found.title, found.standfirst, byline, self.faces)
        first, images = front.page(magazine.NAME, (length(words), where.label))
        pages = [("opener", found.title, first), ("text", "Article", body.markup)]
        if body.sources:
            pages.append(("sources", "Sources", sources(body.sources, self.faces)))
        pages.append(("end", "About this article", end(found, byline, where.label, piece.url, self.faces)))
        name = file_name(order + 1, found.title)
        book = epub.Book(found.title, found.authors, piece.url, found.published,
                         found.title + first_letters(body.markup), magazine.NAME, pages, images | pictures.files)
        path = Path(magazine.NAME) / key / name
        old = self.card / entry.get("file", path)
        epub.write(self.card / path, book, self.fonts)
        if old != self.card / path:
            old.unlink(missing_ok=True)
        added = entry.get("piece", {}).get("added") or date.today().isoformat()
        entry |= {"status": "built", "reason": "", "stamp": self._stamp(entry), "title": found.title,
                  "file": path.as_posix(), "again": bool(failed)}
        entry["piece"] = {
            "file": name, "order": order + 1, "title": found.title, "title_stack": front.stack,
            "standfirst": found.standfirst, "author": byline, "topic": piece.topic, "words": words,
            "published": found.published, "added": added, "shelf": "back"}

    def _unplaced(self, addresses: list[str]) -> None:
        """Articles in the archive or a sitemap that no collection page lists."""
        for name in dict.fromkeys(filter(None, map(magazine.slug, addresses))):
            url = f"{magazine.SITE}/issue/{name}/"
            if url not in self.articles:
                self.articles[url] = {"url": url, "title": "", "set": "", "number": 0, "status": "not built",
                                      "reason": "in the archive or a sitemap, but on no issue or notes page"}

    def _problem(self, address: str, reason: str) -> None:
        self.lists.append({"list": address, "reason": reason})
        self.say(f"{address}: {reason}")

    @property
    def built(self) -> int:
        return sum(entry["status"] == "built" for entry in self.articles.values())

    @property
    def missing(self) -> int:
        return len(self.articles) - self.built

    def _save(self) -> None:
        files.write_json(self.card / REPORT, {"version": 1, "source": magazine.NAME, "built": self.built,
                                              "not_built": self.missing, "stopped": self.stopped,
                                              "lists_with_problems": self.lists,
                                              "articles": list(self.articles.values())})

    def _catalogs(self) -> None:
        """Rewrite the catalogs from what is on the card. The newest issue is new, all others are back."""
        built = [entry for entry in self.articles.values()
                 if entry["status"] == "built" and (self.card / entry["file"]).exists()]
        if not built:
            return
        sets = {entry["set"] for entry in built}
        issues, newest = [], True
        for where in magazine.collections([f"{magazine.SITE}/issue-{key}/" for key in sets]):
            parts: dict[int, list[dict]] = {}
            for entry in built:
                if entry["set"] == where.key:
                    shelf = "new" if where.kind == "issue" and newest else "back"
                    part = parts.setdefault((entry["number"] - 1) // ISSUE_PIECES, [])
                    part.append(entry["piece"] | {"shelf": shelf})
            newest = newest and not parts
            for part in sorted(parts, reverse=True):
                pieces = sorted(parts[part], key=lambda piece: piece["order"], reverse=where.kind == "notes")
                issues.append({"key": where.key + (f"-{part + 1}" if part else ""), "kind": where.kind,
                               "label": where.label + (f", part {part + 1}" if part else ""),
                               "numeral": where.numeral, "pieces": pieces})
        catalog.write(self.card / magazine.NAME, issues)


def first_letters(markup: str) -> str:
    """What the drop cap may need: the start of the first paragraph."""
    first = lxml.etree.fromstring(f"<body>{markup}</body>").find("p[@class='first']")
    return "" if first is None else "".join(first.itertext())[:4]


def sources(found: list[tuple[str, str]], faces: opener.Faces) -> str:
    """The article's links in the order of the text, with addresses to type or copy."""
    lines = [f'<p class="source"><em>{escape(words, quote=False)}</em><br/>{in_lines(shown(address), faces)}</p>'
             for words, address in found]
    return "\n".join(["<h2>Sources</h2>", *lines])


def in_lines(address: str, faces: opener.Faces) -> str:
    return "<br/>".join(escape(line, quote=False) for line in faces.address(address))


def shown(address: str) -> str:
    parts = urlsplit(address)
    query = "&".join(part for part in parts.query.split("&") if part and not part.startswith("utm_"))
    return parts.netloc.removeprefix("www.") + parts.path.rstrip("/") + (f"?{query}" if query else "")


def end(found: magazine.Article, byline: str, label: str, address: str, faces: opener.Faces) -> str:
    """The last page: who wrote it, when, and where it is."""
    who = "About the authors" if len(found.authors) > 1 else "About the author"
    lines = [f"<h2>{who}</h2>"] if found.bio else []
    lines += [f"<p>{escape(text, quote=False)}</p>" for text in found.bio]
    lines[1:2] = [line.replace("<p>", '<p class="open">') for line in lines[1:2]]
    lines += ["<h2>This article</h2>", f'<p class="open">{escape(found.title, quote=False)}</p>',
              f'<p class="source">By {escape(byline, quote=False)}</p>']
    day = date.fromisoformat(found.published)
    lines += [f'<p class="source">Published {day.day} {day:%B %Y}</p>',
              f'<p class="source">{magazine.NAME}, {label}</p>', f'<p class="source">{in_lines(address, faces)}</p>',
              '<p class="source">A personal reading copy. Please don’t share it.</p>']
    return "\n".join(lines)
