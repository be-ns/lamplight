"""An article's text, rebuilt as the small set of XHTML that the firmware lays out well."""

import re
from html import escape
from urllib.parse import parse_qs, urldefrag, urljoin, urlsplit

from .pictures import Pictures
from .words import count, plain, squeeze, tag

INLINE = {"em": "em", "i": "em", "cite": "em", "dfn": "em", "strong": "strong", "b": "strong", "sup": "sup",
          "sub": "sub", "code": "code", "kbd": "code", "del": "s", "s": "s", "strike": "s"}
HEADINGS = {"h1": "h2", "h2": "h2", "h3": "h3", "h4": "h3", "h5": "h3", "h6": "h3", "summary": "h3"}
PARTS = {"p", "div", "section", "article", "header", "footer", "main", "aside", "figcaption", "dl", "dt", "dd",
         "details", "address", "center", "fieldset", "tbody", "tr", "td", "th", "thead", "tfoot", "caption"}
PLAYERS = {"iframe", "video", "audio", "embed", "object"}
CAPTIONS = {"caption", "credit", "credits"}
UNSEEN = dict.fromkeys(map(ord, "\u200b\u2060\ufeff"))
COLUMNS = 3


def tokens(element) -> set[str]:
    """The words an element's class and id are made of: 'post-share' gives post and share."""
    return set(re.split(r"[^a-z0-9]+", f"{element.get('class', '')} {element.get('id', '')}".lower())) - {""}


def is_caption(element) -> bool:
    return tag(element) == "figcaption" or bool(tokens(element) & CAPTIONS or "wp-caption-text" in
                                                element.get("class", "")) and not element.xpath(".//img")


class Body:
    """Walks the page once. `markup` is the text, `sources` the links that were in it."""

    def __init__(self, root, address: str, pictures: Pictures, drop_cap: bool = True):
        self.address, self.pictures = address, pictures
        self.out: list[str] = []
        self.line: list[str] = []
        self.open: list[str] = []  # Inline tags that are open now.
        self.wrap = "p"
        self.style = "first" if drop_cap else "open"
        self.name = ""  # The id the next block gets.
        self.sources: list[tuple[str, str]] = []
        self.captions: dict = {}
        self.targets = self._footnotes(root)
        self._inside(root)
        self._flush()

    @property
    def markup(self) -> str:
        return "\n".join(self.out)

    def _footnotes(self, root) -> dict[str, str]:
        """Ids that a short link further up points to, such as a note's number, with their new names."""
        order = {element: i for i, element in enumerate(root.iter())}
        ids = {element.get("id"): place for element, place in order.items() if element.get("id")}
        targets = {}
        for link in root.iter("a"):
            name = self._fragment(link)
            if name in ids and order[link] < ids[name] and 0 < len(plain(link)) <= 5:
                targets.setdefault(name, f"n{len(targets) + 1}")
        return targets

    def _fragment(self, link) -> str:
        """The id on this same page that a link points to, or an empty string."""
        page, name = urldefrag(urljoin(self.address, link.get("href", "").strip()))
        return name if page == urldefrag(self.address)[0] else ""

    def _inside(self, node) -> None:
        self._text(node.text)
        for child in node:
            self._walk(child)
            self._text(child.tail)

    def _walk(self, node) -> None:
        name = tag(node)
        if not name:
            return
        if node.get("id") in self.targets:
            self.name = self.name or self.targets[node.get("id")]
        if name == "a":
            self._link(node)
        elif name in INLINE:
            self._inline(node, INLINE[name])
        elif name == "br":
            self._break()
        elif name == "q":
            self.line.append("“")
            self._inside(node)
            self.line.append("”")
        elif name == "img":
            self._picture(node)
        elif name in PLAYERS:
            self._player(node)
        elif name == "hr":
            self._flush()
            self.out.append("<hr/>")
        elif name in ("ul", "ol"):
            self._list(node, name)
        elif name == "blockquote":
            self._group(node, "blockquote")
        elif name == "table":
            self._table(node)
        elif name == "figure" or "wp-caption" in node.get("class", "").split():
            self._figure(node)
        elif name in HEADINGS:
            self._block(node, HEADINGS[name])
            self.style = "open"
        elif name == "pre":
            self._pre(node)
        elif is_caption(node) and name in PARTS:
            self._block(node, "caption")
        elif name in PARTS or name == "li":
            if self.wrap == "p":
                self._flush()
            else:
                self._break()
            self._inside(node)
            if self.wrap == "p":
                self._flush()
            else:
                self._break()
        else:
            self._inside(node)

    def _text(self, text: str | None) -> None:
        if text:
            self.line.append(escape(re.sub(r"\s+", " ", text.translate(UNSEEN)), quote=False))

    def _break(self) -> None:
        if self._content():
            self.line.append("<br/>")

    def _content(self) -> str:
        """The open line without loose spaces, empty tags, or line breaks at its ends."""
        text = "".join(self.line) + "".join(f"</{name}>" for name in reversed(self.open))
        last = None
        while text != last:
            last = text
            text = re.sub(r"<(\w+)>(\s*)</\1>", r"\2", text)
            text = re.sub(r"\s*<br/>(\s*<br/>)*\s*", "<br/>", text)
            text = re.sub(r"^((<\w+>)*)(\s|<br/>)+", r"\1", text)
            text = re.sub(r"(\s|<br/>)+((</\w+>)*)$", r"\2", text)
        return text

    def _flush(self) -> None:
        """End the block that is open, if it holds anything."""
        text = self._content()
        self.line = [f"<{name}>" for name in self.open]
        if not text:
            return
        name = f' id="{self.name}"' if self.name else ""
        if self.wrap == "li":
            self.out.append(text)
            return
        self.name = ""
        if self.wrap == "p":
            style = f' class="{self.style}"' if self.style else ""
            if self.style == "first" and len(re.sub("<[^>]*>", "", text)) < 120:
                style = ' class="open"'  # Too short to stand beside a letter of three lines.
            self.style = ""
            self.out.append(f"<p{name}{style}>{text}</p>")
        elif self.wrap == "caption":
            self.out.append(f'<p{name} class="caption">{text}</p>')
        else:
            self.out.append(f"<{self.wrap}{name}>{text}</{self.wrap}>")

    def _block(self, node, wrap: str) -> None:
        self._flush()
        before, self.wrap = self.wrap, wrap
        self._inside(node)
        self._flush()
        self.wrap = before

    def _inline(self, node, name: str) -> None:
        if name in self.open:
            self._inside(node)
            return
        self.open.append(name)
        self.line.append(f"<{name}>")
        self._inside(node)
        self.open.pop()
        self.line.append(f"</{name}>")

    def _group(self, node, name: str) -> None:
        """A quote: its tags are only written if something is in it."""
        self._flush()
        start, wrap, self.wrap, style, self.style = len(self.out), self.wrap, "p", self.style, "open"
        self._inside(node)
        self._flush()
        self.wrap, self.style = wrap, style
        if len(self.out) > start:
            self.out.insert(start, f"<{name}>")
            self.out.append(f"</{name}>")
            self.style = "" if style == "first" else style

    def _list(self, node, name: str) -> None:
        self._flush()
        start, wrap = len(self.out), self.wrap
        for item in node:
            if tag(item) in ("ul", "ol"):
                self._list(item, tag(item))
                continue
            if not tag(item):
                continue
            place = len(self.out)
            self.wrap = "li"
            self._walk(item)
            self._flush()
            self.wrap = wrap
            if len(self.out) > place:
                named = f' id="{self.name}"' if self.name else ""
                self.name = ""
                self.out.insert(place, f"<li{named}>")
                self.out.append("</li>")
        if len(self.out) > start:
            self.out.insert(start, f"<{name}>")
            self.out.append(f"</{name}>")
            self.style = "open" if self.style == "first" else self.style

    def _link(self, node) -> None:
        """Links to notes stay links. Others become plain text and are listed under Sources."""
        name, words, picture = self._fragment(node), plain(node), node.xpath(".//img")
        if name:
            if name in self.targets and 0 < len(words) <= 5 and not picture:
                self.line.append(f'<a href="#{self.targets[name]}">')
                self._inside(node)
                self.line.append("</a>")
            elif re.search(r"\w", words) or picture:
                self._inside(node)  # An arrow back to the text is left out: the reader has a way back.
            return
        self.source(node)
        self._inside(node)

    def source(self, node) -> None:
        address, words = urljoin(self.address, node.get("href", "").strip()), plain(node)
        web = node.get("href") and urlsplit(address).scheme in ("http", "https")
        if words and web and address not in [known for _, known in self.sources]:
            self.sources.append((words, address))

    def _picture(self, node) -> None:
        source = best_source(node)
        if tokens(node) & {"emoji", "smiley"}:
            self._text(node.get("alt"))
        elif not source:
            self.pictures.notes.append("a picture without an address was left out")
        elif node.get("width") != "1":  # That would be a counter, not a picture.
            self._add(self.pictures.picture(urljoin(self.address, source), squeeze(node.get("alt", "")),
                                            self.captions.pop(node, "")))

    def _add(self, markup: str) -> None:
        self._flush()
        self.out.append(markup)

    def _player(self, node) -> None:
        source = (node.get("src") or node.get("data-src") or node.get("data") or
                  "".join(node.xpath("(.//source/@src)[1]")))
        address = urljoin(self.address, source)
        if source and urlsplit(address).scheme in ("http", "https"):
            title = squeeze(node.get("title", "")) or urlsplit(address).netloc
            self._add(self.pictures.code(title, watch(address)))

    def _figure(self, node) -> None:
        """Pictures or tables with their caption, which goes with the last of them."""
        self._flush()

        def own(part) -> bool:
            """Not in a figure inside this one, and not in a caption."""
            above = next(a for a in part.iterancestors() if a is node or tag(a) == "figure" or is_caption(a))
            return above is node

        notes = [part for part in node.iterdescendants() if tag(part) and is_caption(part) and own(part)]
        shown = [part for part in node.iter("img", "table") if own(part)]
        text = " ".join(filter(None, map(plain, notes)))
        for note in notes:
            for link in note.iter("a"):
                self.source(link)
            note.text, note[:] = None, []
        if shown and text:
            self.captions[shown[-1]] = text
        self._inside(node)
        self._flush()
        if text and (not shown or self.captions.pop(shown[-1], "")):
            self._add(f'<p class="caption">{escape(text)}</p>')

    def _pre(self, node) -> None:
        lines = "".join(node.itertext()).strip("\n").split("\n")
        self._add("<pre>" + "<br/>".join(escape(line, quote=False) for line in lines) + "</pre>")

    def _table(self, node) -> None:
        """Up to three columns stay a table. Wider ones become pictures."""
        self._flush()
        if node.xpath(".//img | .//iframe | .//video | .//table | .//ul | .//ol"):
            self._inside(node)  # A table used for layout.
            return
        for link in node.iter("a"):
            self.source(link)
        rows, header = grid(node)
        caption = self.captions.pop(node, "")
        title = " ".join(plain(part) for part in node.iter("caption"))
        if title:
            self.out.append(f'<p class="caption">{escape(title)}</p>')
        if rows and len(rows[0]) > COLUMNS:
            self.out.append(self.pictures.table(rows, header, caption))
            return
        lines = []
        for i, row in enumerate(rows):
            cell = "th" if header and i == 0 else "td"
            lines.append("<tr>" + "".join(f"<{cell}>{escape(text, quote=False)}</{cell}>" for text in row) + "</tr>")
        self.out += ["<table>", *lines, "</table>"] if lines else []
        self.out += [f'<p class="caption">{escape(caption)}</p>'] if caption else []


def grid(node) -> tuple[list[list[str]], bool]:
    """A table's text as equal rows, with merged cells filled up, and whether the first row is a header."""
    rows, below, header = [], {}, False
    for line in node.iter("tr"):
        row, cells = [], [cell for cell in line if tag(cell) in ("td", "th")]
        for cell in cells:
            while below.get(len(row), 0) > 0:
                below[len(row)] -= 1
                row.append("")
            across, down = (span(cell.get(name)) for name in ("colspan", "rowspan"))
            for i in range(across):
                below[len(row)] = down - 1
                row.append(plain(cell) if i == 0 else "")
        while below.get(len(row), 0) > 0:
            below[len(row)] -= 1
            row.append("")
        if any(row):
            header = header or (not rows and all(tag(cell) == "th" for cell in cells))
            header = header or (not rows and tag(line.getparent()) == "thead")
            rows.append(row)
    width = max(map(len, rows), default=0)
    return [row + [""] * (width - len(row)) for row in rows], header and len(rows) > 1


def span(value: str | None) -> int:
    return min(20, max(1, int(value))) if value and value.isdigit() else 1


def best_source(image) -> str:
    """The address of the picture: the smallest version that is sharp enough, or the plain one."""
    sets = [image.get("srcset"), image.get("data-srcset"), image.get("data-lazy-srcset")]
    sets += image.xpath("ancestor::picture[1]//source/@srcset")
    wide = sorted((int(width), address) for text in filter(None, sets)
                  for address, width in re.findall(r"(\S+)\s+(\d+)w", text) if not address.startswith("data:"))
    if wide:
        return next((address for width, address in wide if width >= 1200), wide[-1][1])
    plain_ones = [image.get(name, "") for name in ("data-src", "data-lazy-src", "data-original", "src")]
    return next((address for address in plain_ones if address and not address.startswith("data:")), "")


def watch(address: str) -> str:
    """The page to open for an embedded player, where that is easy to know."""
    parts = urlsplit(address)
    video = re.fullmatch(r"/embed/([\w-]+)", parts.path)
    if parts.netloc.endswith(("youtube.com", "youtube-nocookie.com")) and video:
        start = parse_qs(parts.query).get("start", [""])[0]
        return f"https://youtu.be/{video[1]}" + (f"?t={start}" if start.isdigit() else "")
    video = re.fullmatch(r"/video/(\d+)", parts.path)
    if parts.netloc == "player.vimeo.com" and video:
        return f"https://vimeo.com/{video[1]}"
    return address


def words_in(document) -> int:
    """The author's words in a page press wrote: not press's own, and with those shown as pictures."""
    text = plain(document, skip=lambda node: "made" in node.get("class", "").split() or tag(node) == "head")
    return count(text) + sum(int(n) for n in document.xpath("//@data-words"))
