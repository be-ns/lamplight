"""The magazine: from its lists to EPUBs and catalogs on the card, newest issue first."""

import hashlib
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
from .pictures import Pictures
from .words import file_name, length, within

MAKE = 1  # Raise this when the EPUBs change, so all of them are built again.
REPORT = "press-report.json"


def display_font(fonts: Path) -> Path:
    return fonts / "LamplightDisplay" / "LamplightDisplay-Regular.ttf"


class Archive:
    def __init__(self, card: Path, fetcher: Fetcher, redraws: Path, say: Callable[[str], None] = print):
        self.card, self.fetcher, self.redraws, self.say = card, fetcher, redraws, say
        self.fonts = card / ".fonts"
        self.face = opener.Face(display_font(self.fonts))
        report = files.read_json(card / REPORT) or {}
        # By address. Articles without a collection are looked at again on every run.
        self.articles = {entry["url"]: entry for entry in report.get("articles", []) if entry["set"]}
        self.lists: list[dict] = []
        self.stopped = ""

    def run(self, fresh: bool) -> None:
        """Build everything that is missing. `fresh` asks the site again for the lists that can grow."""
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
        try:
            address, pages = where.url, 0
            while address and pages < 40:
                page = self.fetcher.get(address, fresh)
                where.pieces += magazine.listed(page)
                address, pages = magazine.next_page(page), pages + 1
            if not where.pieces:
                self._problem(where.url, "no articles found on the page")
        except (Missing, ValueError) as error:
            self._problem(where.url, str(error))
        self._number(where)
        for piece in where.pieces:
            entry = self.articles[piece.url]
            if entry["set"] == where.key and not self._done(entry):
                self._build(piece, where, entry)
                self._save()

    def _number(self, where: magazine.Collection) -> None:
        """New pieces get the next numbers. A piece keeps its number: it is part of the file's name.

        Notes are listed from the newest, and new ones keep coming, so they are counted from the oldest.
        """
        last = max((entry["number"] for entry in self.articles.values() if entry["set"] == where.key), default=0)
        for piece in reversed(where.pieces) if where.kind == "notes" else where.pieces:
            if piece.url not in self.articles:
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
        except (Missing, ValueError, lxml.etree.XMLSyntaxError) as error:
            entry["reason"] = str(error)
            if before["status"] == "built":
                entry.clear()
                entry |= before | {"reason": f"kept the earlier EPUB: {error}"}
        reason = f", {entry['reason']}" if entry["reason"] else ""
        self.say(f"{where.label}: {piece.title}: {entry['status']}{reason}")

    def _make(self, piece: magazine.Listed, where: magazine.Collection, entry: dict) -> None:
        page = self.fetcher.get(piece.url)
        found = magazine.article(page, piece)
        failed = []

        def load(address: str) -> bytes:
            try:
                return self.fetcher.get(address).body
            except Missing as error:
                failed.extend([] if error.final else [address])
                raise

        pictures = Pictures(load, magazine.slug(piece.url), self.fonts, self.redraws)
        body = Body(found.text, page.url, pictures)
        words = words_in(lxml.etree.fromstring(epub.XHTML.format(title="", body=body.markup).encode()))
        notes = pictures.notes + ([] if found.published else ["no date found"])
        entry |= {"page_words": found.words, "epub_words": words, "left_out": found.left_out, "notes": notes}
        if not within(words, found.words):
            raise ValueError(f"the page has {found.words} words and the EPUB {words}, more than 2% apart")
        if not found.authors:
            found.authors = [magazine.NAME]
            notes.append("no author found")

        part, order = divmod(entry["number"] - 1, ISSUE_PIECES)
        key = where.key + (f"-{part + 1}" if part else "")
        byline = " and ".join(filter(None, [", ".join(found.authors[:-1]), found.authors[-1]]))
        stack = opener.stack(found.title, self.face, opener.room_for_title(found.standfirst, byline))
        pages = [("opener", found.title,
                  opener.page(stack, found.standfirst, byline, f"{length(words)} · {where.label}")),
                 ("text", "Article", body.markup)]
        if body.sources:
            pages.append(("sources", "Sources", sources(body.sources)))
        pages.append(("end", "About this article", end(found, byline, where.label, piece.url)))
        name = file_name(order + 1, found.title)
        book = epub.Book(found.title, found.authors, piece.url, found.published,
                         found.title + first_letters(body.markup), pages, pictures.files)
        path = Path(magazine.NAME) / key / name
        old = self.card / entry.get("file", path)
        epub.write(self.card / path, book, display_font(self.fonts))
        if old != self.card / path:
            old.unlink(missing_ok=True)
        added = entry.get("piece", {}).get("added") or date.today().isoformat()
        entry |= {"status": "built", "reason": "", "stamp": self._stamp(entry), "title": found.title,
                  "file": path.as_posix(), "again": bool(failed)}
        entry["piece"] = {
            "file": name, "order": order + 1, "title": found.title, "title_stack": stack,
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
    text = markup.partition('class="first">')[2]
    return "".join(lxml.etree.fromstring(f"<p>{text.partition('</p>')[0]}</p>").itertext())[:4] if text else ""


def sources(found: list[tuple[str, str]]) -> str:
    """The article's links in the order of the text, with addresses to type or copy."""
    lines = [f'<p class="source">{escape(words, quote=False)}<br/>{escape(shown(address), quote=False)}</p>'
             for words, address in found]
    return "\n".join(["<h2>Sources</h2>", *lines])


def shown(address: str) -> str:
    parts = urlsplit(address)
    query = "&".join(part for part in parts.query.split("&") if part and not part.startswith("utm_"))
    return parts.netloc.removeprefix("www.") + parts.path.rstrip("/") + (f"?{query}" if query else "")


def end(found: magazine.Article, byline: str, label: str, address: str) -> str:
    """The last page: who wrote it, when, and where it is."""
    lines = ["<h2>About the author</h2>", f'<p class="open">{escape(found.bio, quote=False)}</p>'] if found.bio else []
    lines += ["<h2>This article</h2>", f'<p class="open">{escape(found.title, quote=False)}</p>',
              f'<p class="source">By {escape(byline, quote=False)}</p>']
    if found.published:
        day = date.fromisoformat(found.published)
        lines.append(f'<p class="source">Published {day.day} {day:%B %Y}</p>')
    lines += [f'<p class="source">{magazine.NAME}, {label}</p>', f'<p class="source">{escape(address)}</p>',
              '<p class="source">A personal reading copy. Please don’t share it.</p>']
    return "\n".join(lines)
