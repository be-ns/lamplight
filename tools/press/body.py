"""An article's text, rebuilt as the small set of XHTML that the firmware lays out well."""

import re
from copy import deepcopy
from html import escape, unescape
from urllib.parse import parse_qs, urldefrag, urlsplit

import lxml.etree

from .pictures import Pictures, captioned
from .record import Record
from .words import INLINE, SIGNS, UNSEEN, count, join, plain, squeeze, tag

MARKS = {"em": "em", "i": "em", "cite": "em", "dfn": "em", "strong": "strong", "b": "strong", "sup": "sup",
         "sub": "sub", "code": "code", "kbd": "code", "del": "s", "s": "s", "strike": "s"}
HEADINGS = {"h1": "h2", "h2": "h2", "h3": "h3", "h4": "h3", "h5": "h3", "h6": "h3", "summary": "h3"}
PARTS = {"p", "div", "section", "article", "header", "footer", "main", "aside", "figcaption", "dl", "dt", "dd",
         "details", "address", "center", "fieldset", "tbody", "tr", "td", "th", "thead", "tfoot", "caption"}
PLAYERS = {"iframe", "video", "audio", "embed", "object"}
DRAWINGS = {"svg", "canvas"}
HOLDERS = ("p", "li", "td", "th", "h2", "h3", "h4", "pre")  # What a note's id can be put on.
CAPTIONS = {"caption", "credit", "credits"}
ANCHOR = re.compile("<anchor [^>]*>")
COLUMNS = 3
RAISED = str.maketrans("0123456789n", "⁰¹²³⁴⁵⁶⁷⁸⁹ⁿ")
LOWERED = str.maketrans("0123456789", "₀₁₂₃₄₅₆₇₈₉")


def tokens(element) -> set[str]:
    """The words an element's class is made of: 'post-share' gives post and share.

    Ids are not looked at: a site can make them from the author's headings.
    """
    return set(re.split(r"[^a-z0-9]+", element.get("class", "").lower())) - {""}


def is_caption(element) -> bool:
    return tag(element) == "figcaption" or bool(tokens(element) & CAPTIONS or "wp-caption-text" in
                                                element.get("class", "")) and not element.xpath(".//img")


class Body:
    """Walks the page once. `markup` is the text, `sources` the links in it, `record` what was left out or changed.

    Where a note may be, the walk leaves an <anchor/>. At the end its id goes to the block around or after it.
    """

    def __init__(self, root, address: str, pictures: Pictures, record: Record, drop_cap: bool = True):
        self.address, self.pictures, self.record = address, pictures, record
        self.out: list[str] = []
        self.line: list[str] = []
        self.open: list[str] = []  # Inline tags that are open now, with their attributes.
        self.wrap = "p"  # What the open line will be. "line" is a caption or a cell, which has no blocks.
        self.style = "first" if drop_cap else "open"
        self.sources: list[tuple[str, str]] = []
        self.captions: dict = {}
        self.targets = self._footnotes(root)
        self._inside(root)
        self._flush()
        self.markup = self._settle("\n".join(self.out))

    def _footnotes(self, root) -> dict[str, str]:
        """Ids that a short link further up points to, such as a note's number, with their new names."""
        places, links, targets = {}, {}, {}
        for place, element in enumerate(root.iter()):
            for name in names(element):
                places.setdefault(name, place)
            if tag(element) == "a" and 0 < len(plain(element)) <= 5:
                links.setdefault(self._fragment(element), place)
        for name, place in links.items():
            if name in places and place < places[name]:
                targets[name] = f"n{len(targets) + 1}"
        return targets

    def _fragment(self, link) -> str:
        """The id on this same page that a link points to, or an empty string."""
        page, name = urldefrag(join(self.address, link.get("href")))
        return name if page == urldefrag(self.address)[0] else ""

    def _settle(self, markup: str) -> str:
        """Put every anchor's id on a block, and make links whose target was not written plain text."""
        if not self.targets or not markup:
            return markup
        root = lxml.etree.fromstring(f"<body>{markup}</body>")
        placed = {}
        for anchor in root.iter("anchor"):
            block = next(anchor.iterancestors(*HOLDERS), None)
            if block is None:
                block = next(iter(anchor.xpath("following::*[not(self::anchor)][1]")), None)
            if block is not None and anchor.get("id") not in placed:
                if "id" not in block.attrib:
                    block.set("id", anchor.get("id"))
                placed[anchor.get("id")] = block.get("id")
        for link in root.iter("a"):
            target = placed.get(link.get("href")[1:])
            if target:
                link.set("href", f"#{target}")
            else:
                link.tag = "anchor"
        lxml.etree.strip_tags(root, "anchor")
        return lxml.etree.tostring(root, encoding="unicode")[len("<body>"):-len("</body>")]

    def _inside(self, node) -> None:
        self._text(node.text)
        for child in node:
            self._walk(child)
            self._text(child.tail)

    def _walk(self, node) -> None:
        name = tag(node)
        if not name:
            return
        self._anchor(node)
        if name == "a":
            self._link(node)
        elif name in MARKS:
            self._inline(node, MARKS[name])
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
        elif name in DRAWINGS:
            self._add(self.pictures.missing("press can't read a drawing that is part of the page", node.get("alt", ""),
                                            self.captions.pop(node, "")))
        elif self.wrap == "line":
            space = "" if name in INLINE else " "
            self.line.append(space)
            self._inside(node)
            self.line.append(space)
        elif name == "hr":
            self._flush()
            self.out.append("<hr/>")
            self.style = self.style or "open"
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
            self.style = self.style if self.style == "first" else "open"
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
            if name == "math":
                self.record.note("a formula is set as plain text")
            self._inside(node)

    def _anchor(self, node) -> None:
        self.line += [f'<anchor id="{self.targets[name]}"/>' for name in names(node) if name in self.targets]

    def _text(self, text: str | None) -> None:
        if text:
            self.line.append(escape(re.sub(r"\s+", " ", self._signs(text)), quote=False))

    def _signs(self, text: str) -> str:
        """The text with signs the reader can show, and a note for each that was replaced."""
        for sign in sorted({*text} & {*map(chr, SIGNS)}):
            self.record.note(f"{sign} is set as {sign.translate(SIGNS)}, because the reader's fonts don't have it")
        return text.translate(UNSEEN).translate(SIGNS)

    def _break(self) -> None:
        if self.wrap == "line":
            self.line.append(" ")
        elif self._content():
            self.line.append("<br/>")

    def _content(self) -> str:
        """The open line without anchors, loose spaces, empty tags, or line breaks at its ends."""
        text = "".join(self.line) + "".join(f"</{name.split()[0]}>" for name in reversed(self.open))
        text, last = ANCHOR.sub("", text), None
        while text != last:
            last = text
            text = re.sub(r"<(\w+)( [^<>]*)?>(\s*)</\1>", r"\3", text)
            text = re.sub(r"\s*<br/>(\s*<br/>)*\s*", "<br/>", text)
            text = re.sub(r"^((<\w+[^<>/]*>)*)(\s|<br/>)+", r"\1", text)
            text = re.sub(r"(\s|<br/>)+((</\w+>)*)$", r"\2", text)
        # The mark of a note stands at its word, not at the next one or alone on a new line.
        text = re.sub(r"(?<!</sup>)\s+(<sup><a href=[^>]*>[^<]*</a></sup>)(?=\w)", r"\1 ", text)
        return re.sub(r"(?<!</sup>)\s+(?=<sup><a href=)", "", text)

    def _flush(self) -> None:
        """End the block that is open, if it holds anything. Anchors without a block wait for the next one."""
        text, anchors = self._content(), "".join(ANCHOR.findall("".join(self.line)))
        self.line = [f"<{name}>" for name in self.open]
        if not text:
            self.out += [anchors] if anchors else []
        elif self.wrap == "li":
            self.out.append(anchors + text)
        elif self.wrap == "p":
            style = f' class="{self.style}"' if self.style else ""
            if self.style == "first" and (len(bare(text)) < 120 or re.match(r"\W*\d", bare(text))):
                style = ' class="open"'  # Too short to stand beside a letter of three lines, or a number.
            self.style = ""
            self.out.append(f"<p{style}>{anchors}{text}</p>")
        elif self.wrap == "caption":
            self.out.append(captioned(anchors + text))
        else:
            self.out.append(f"<{self.wrap}>{anchors}{text}</{self.wrap}>")

    def _apart(self, node, *above) -> str:
        """A caption or a table cell as one line of markup. Pictures in it go to the page before it.

        Ids on the elements `above` it are put on it too.
        """
        before = self.line, self.open, self.wrap
        self.line, self.open, self.wrap = [], [], "line"
        for part in (*above, node):
            self._anchor(part)
        self._inside(node)
        text = "".join(ANCHOR.findall("".join(self.line))) + re.sub(r"\s+", " ", self._content())
        self.line, self.open, self.wrap = before
        return text

    def _wrote(self, start: int) -> bool:
        """Whether anything but anchors was written since `start`."""
        return ANCHOR.sub("", "".join(self.out[start:])) != ""

    def _block(self, node, wrap: str) -> None:
        self._flush()
        before, self.wrap = self.wrap, wrap
        self._inside(node)
        self._flush()
        self.wrap = before

    def _inline(self, node, name: str) -> None:
        """An inline tag. One inside another of its kind adds nothing."""
        if name.split()[0] in [other.split()[0] for other in self.open]:
            self._inside(node)
            return
        self.open.append(name)
        self.line.append(f"<{name}>")
        self._inside(node)
        self.open.pop()
        self.line.append(f"</{name.split()[0]}>")

    def _group(self, node, name: str) -> None:
        """A quote: its tags are only written if something is in it."""
        self._flush()
        start, wrap, self.wrap, style, self.style = len(self.out), self.wrap, "p", self.style, "open"
        self._inside(node)
        self._flush()
        self.wrap, self.style = wrap, style
        if self._wrote(start):
            self.out.insert(start, f"<{name}>")
            self.out.append(f"</{name}>")

    def _list(self, node, name: str) -> None:
        """A list. The firmware counts from 1, so other numbers are written into the items."""
        self._flush()
        start, wrap, items = len(self.out), self.wrap, list(node.iterchildren("li"))
        step = -1 if "reversed" in node.attrib else 1
        first = int(node.get("start")) if whole(node.get("start")) else 1 if step == 1 else len(items)
        counted = name == "ol" and (first != 1 or step == -1 or any(whole(item.get("value")) for item in items))
        number = first - step

        def item(fill, label: str = "") -> None:
            place = len(self.out)
            self.wrap = "li"
            fill()
            self._flush()
            self.wrap = wrap
            if self._wrote(place):
                label = f'<span class="made">{label}. </span>' if label else ""
                self.out[place] = label + self.out[place]
                self.out.insert(place, "<li>")
                self.out.append("</li>")

        item(lambda: self._text(node.text))
        for child in node:
            if tag(child) in ("ul", "ol"):
                self._list(child, tag(child))
            elif tag(child):
                number = int(child.get("value")) if whole(child.get("value")) else number + step
                item(lambda child=child: self._walk(child), str(number) if counted else "")
            item(lambda child=child: self._text(child.tail))
        if self._wrote(start):
            self.out.insert(start, f'<{name} class="counted">' if counted else f"<{name}>")
            self.out.append(f"</{name}>")
            self.style = "open" if self.style == "first" else self.style

    def _link(self, node) -> None:
        """Links to notes stay links. Others become plain text and are listed under Sources."""
        name, words, picture = self._fragment(node), plain(node), node.xpath(".//img")
        if name in self.targets and 0 < len(words) <= 5 and not picture:
            self._inline(node, f'a href="#{self.targets[name]}"')
        elif name and words and not re.search(r"\w", words) and not picture:
            self.record.drop("an arrow back to the text", words)
        else:
            self.source(node)
            self._inside(node)

    def source(self, node) -> None:
        """Keep a link's address for the list of sources, unless it points to this same page."""
        address, words = join(self.address, node.get("href")), plain(node)
        if self._fragment(node):
            return
        web = urlsplit(address).scheme in ("http", "https")
        if words and node.get("href") and not web:
            self.record.note(f"a link that is not to a web page is only text: {node.get('href')}")
        if words and web and address not in [known for _, known in self.sources]:
            self.sources.append((words, address))

    def _picture(self, node) -> None:
        source, alt = join(self.address, best_source(node)), squeeze(unescape(node.get("alt", "")))
        if tokens(node) & {"emoji", "smiley"}:
            self._text(node.get("alt"))
        elif not source:
            self.record.drop("a picture without an address", alt, 1)
        elif node.get("width") == "1":
            self.record.drop("a picture one pixel wide, which only counts visits", others=1)
        else:
            self._add(self.pictures.picture(source, alt, self.captions.pop(node, "")))

    def _add(self, markup: str) -> None:
        """Something between blocks. A caption or a cell goes on after it."""
        if self.wrap != "line":
            self._flush()
        self.out.append(markup)

    def _player(self, node) -> None:
        sources = [node.get(name) for name in ("src", "data-src", "data-lazy-src", "data")]
        sources += node.xpath(".//source/@src | .//source/@data-src")
        found = [address for address in (join(self.address, source) for source in sources)
                 if urlsplit(address).scheme in ("http", "https")]
        if found and still(found[0]):
            self._add(self.pictures.still(squeeze(node.get("title", "")) or "A chart", still(found[0]), found[0]))
        elif found:
            kind = {"video": "A video", "audio": "A recording"}.get(tag(node), urlsplit(found[0]).netloc)
            title = squeeze(node.get("title", "")) or kind
            self._add(self.pictures.code(title, watch(found[0])))
        else:
            self.record.drop("a player without an address", squeeze(node.get("title", "")), 1)

    def _figure(self, node) -> None:
        """Pictures or tables with their caption, which goes with the last of them."""
        self._flush()

        def own(part) -> bool:
            """Not in a figure inside this one, and not in a caption."""
            above = next(a for a in part.iterancestors() if a is node or tag(a) == "figure" or is_caption(a))
            return above is node

        notes = [part for part in node.iterdescendants() if tag(part) and is_caption(part) and own(part)]
        shown = [part for part in node.iter("img", "table", *DRAWINGS) if own(part)]
        text = " ".join(filter(None, map(self._apart, notes)))
        for note in notes:
            note.text, note[:] = None, []
            note.attrib.pop("id", None)  # Its anchor is in the caption by now.
        if shown and text:
            self.captions[shown[-1]] = text
        self._inside(node)
        self._flush()
        if text and (not shown or self.captions.pop(shown[-1], "")):
            self._add(captioned(text))

    def _pre(self, node) -> None:
        text = spelled(node)
        for line in text.iter("br"):
            line.tail = "\n" + (line.tail or "")
        for part in node.iterdescendants():
            self._anchor(part)
        lines = self._signs("".join(text.itertext())).strip("\n").split("\n")
        self._add("<pre>" + "<br/>".join(escape(line, quote=False) for line in lines) + "</pre>")

    def _table(self, node) -> None:
        """Up to three columns stay a table. Wider ones become pictures."""
        self._flush()
        if next(node.iterdescendants("img", "table", "ul", "ol", "pre", *PLAYERS, *DRAWINGS), None) is not None:
            self._inside(node)  # A table used for layout.
            return
        for link in node.iter("a"):
            self.source(link)
        rows, header = grid(node)
        caption = self.captions.pop(node, "")
        self.out += filter(None, [captioned(" ".join(map(self._apart, node.iter("caption"))))])
        if rows and len(rows[0]) > COLUMNS:
            for part in node.iterdescendants():
                self._anchor(part)
            self._signs(plain(node))
            self._add(self.pictures.table(rows, header, caption))
            return
        rows, _ = grid(node, self._cell)
        lines = []
        for i, row in enumerate(rows):
            cell = "th" if header and i == 0 else "td"
            lines.append("<tr>" + "".join(f"<{cell}>{text}</{cell}>" for text in row) + "</tr>")
        self.out += ["<table>", *lines, "</table>"] if lines else []
        self.out += filter(None, [captioned(caption)])

    def _cell(self, cell) -> str:
        """A cell's markup. An id on its row counts as an id on the row's first cell."""
        first = next(cell.getparent().iterchildren("td", "th"))
        return self._apart(cell, *([cell.getparent()] if cell is first else []))


def names(element) -> list[str]:
    """The names a link can use for this element: its id, and for old pages <a name>."""
    found = [element.get("id"), element.get("name") if tag(element) == "a" else None]
    return list(dict.fromkeys(filter(None, found)))


def bare(markup: str) -> str:
    return re.sub("<[^>]*>", "", markup)


def spelled(node):
    """A copy with raised and lowered text spelled out, for places without <sup>: 10⁹, CO₂, 19th, 14,000^a."""
    whole = deepcopy(node)
    for part in list(whole.iter("sup", "sub")):
        text, signs, mark = (plain(part), RAISED, "^") if tag(part) == "sup" else (plain(part), LOWERED, "_")
        joined = text.translate(signs) if all(ord(c) in signs for c in text) else mark + text
        after = " " if part.text_content()[-1:].isspace() else ""
        part[:], part.text = [], (text if text in ("st", "nd", "rd", "th") else joined) + after
    return whole


def spell(cell) -> str:
    """A cell's text for a picture, which has no soft hyphens."""
    return plain(spelled(cell)).translate(UNSEEN).translate(SIGNS).replace("\xad", "")


def grid(node, read=spell) -> tuple[list[list[str]], bool]:
    """A table's cells as equal rows, with merged cells filled up, and whether the first row is a header."""
    lines = list(node.iter("tr"))
    taken: dict[tuple[int, int], str] = {}
    for y, line in enumerate(lines):
        x = 0
        rest = sum(other.getparent() is line.getparent() for other in lines[y:])  # A cell ends with its section.
        for cell in line.iterchildren("td", "th"):
            while (y, x) in taken:
                x += 1
            across, down = (span(cell.get(name)) for name in ("colspan", "rowspan"))
            text = read(cell)
            for below in range(min(down, rest)):
                for beside in range(across):
                    taken.setdefault((y + below, x + beside), "" if below or beside else text)
            x += across
    width = max((x for _, x in taken), default=-1) + 1
    rows = [(line, [taken.get((y, x), "") for x in range(width)]) for y, line in enumerate(lines)]
    rows = [(line, row) for line, row in rows if any(row)]
    first = rows[0][0] if len(rows) > 1 else None
    header = first is not None and (tag(first.getparent()) == "thead" or not first.xpath("td"))
    return [row for _, row in rows], header


def span(value: str | None) -> int:
    return min(20, max(1, int(value))) if whole(value) else 1


def whole(value: str | None) -> bool:
    return re.fullmatch("[0-9]{1,6}", value or "") is not None


def best_source(image) -> str:
    """The address of the picture: the smallest version that is sharp enough, or the plain one."""
    sets = [image.get("srcset"), image.get("data-srcset"), image.get("data-lazy-srcset")]
    sets += image.xpath("ancestor::picture[1]//source/@srcset")
    wide = sorted((float(width), address) for text in filter(None, sets)
                  for address, width in re.findall(r"([^\s,]\S*)\s+(\d+(?:\.\d+)?)w", text)
                  if not address.startswith("data:"))
    if wide:
        return next((address for width, address in wide if width >= 1200), wide[-1][1])
    plain_ones = [image.get(name, "") for name in ("data-src", "data-lazy-src", "data-original", "src")]
    return next((address for address in plain_ones if address and not address.startswith("data:")), "")


def still(address: str) -> str:
    """The picture that a chart in a frame has of itself, for places that can't run it, or an empty string."""
    chart = re.fullmatch(r"https://datawrapper\.dwcdn\.net/(\w+)(/\d+)?/?", address.partition("?")[0])
    return f"https://datawrapper.dwcdn.net/{chart[1]}/full.png" if chart else ""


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
