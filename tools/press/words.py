"""Words: reading text out of markup, counting it, and naming files."""

import math
import re
import unicodedata
from urllib.parse import urljoin, urlsplit

WORDS_A_MINUTE = 230
# Signs that the reader's fonts don't have, and what to set instead. Without this all would be the same empty box.
SIGNS = str.maketrans(dict.fromkeys("✓✔☑", "√") | dict.fromkeys("✗✘✕✖☒", "×") |
                      {"‑": "-", "⁻": "¯", "ɑ": "α", "ḵ": "k", "⅐": "¹⁄₇", "⅑": "¹⁄₉", "⅒": "¹⁄₁₀", "⅕": "¹⁄₅",
                       "⅖": "²⁄₅", "⅗": "³⁄₅", "⅘": "⁴⁄₅", "⅙": "¹⁄₆", "⅚": "⁵⁄₆", "℃": "°C", "℉": "°F"})
NAME_LIMIT = 60
# Letters that Unicode does not split into a plain letter and an accent.
PLAIN = str.maketrans({"ø": "o", "Ø": "O", "æ": "ae", "Æ": "AE", "œ": "oe", "Œ": "OE", "ß": "ss", "ł": "l",
                       "Ł": "L", "đ": "d", "Đ": "D", "ð": "d", "þ": "th", "&": " and ", "'": "", "’": "", "‘": ""})
INLINE = {"a", "abbr", "b", "bdi", "bdo", "cite", "code", "data", "del", "dfn", "em", "font", "i", "ins", "kbd",
          "mark", "q", "s", "samp", "small", "span", "strike", "strong", "sub", "sup", "time", "tt", "u", "var", "wbr"}
UNSEEN = dict.fromkeys(map(ord, "\u200b\u2060\ufeff"))
NOT_XML = re.compile("[^\t\n\r\x20-\ud7ff\ue000-\ufffd\U00010000-\U0010ffff]")


def tag(element) -> str:
    """The element's name without a namespace; empty for comments and the like."""
    return element.tag.rpartition("}")[2].lower() if isinstance(element.tag, str) else ""


def plain(element, skip=None) -> str:
    """The element's text on one line. Blocks are separated by a space, inline tags are not."""
    parts = []

    def walk(node):
        name = tag(node)
        if name and not (skip and skip(node)):
            space = "" if name in INLINE else " "
            parts.append(space)
            parts.append(node.text or "")
            for child in node:
                walk(child)
                parts.append(child.tail or "")
            parts.append(space)

    walk(element)
    return squeeze("".join(parts))


def squeeze(text: str) -> str:
    return " ".join(text.split())


def scrub(root):
    """The same tree without the characters that XHTML does not allow, which pages can hold as &#1; or &#xFFFF;."""
    for node in root.iter():
        if tag(node):
            node.text = NOT_XML.sub("", node.text or "")
            for name, value in node.attrib.items():
                node.set(name, NOT_XML.sub("", value))
        node.tail = NOT_XML.sub("", node.tail or "")
    return root


def same(one: str, other: str) -> bool:
    """Whether two lines say the same, whatever their capitals, quotes and spaces."""
    return bare(one) == bare(other) != []


def bare(text: str) -> list[str]:
    return re.findall(r"\w+", text.lower())


def join(base: str, address: str | None) -> str:
    """The complete address of a link on the page `base`, or an empty string if there is none or it is malformed."""
    try:
        whole = urljoin(base, (address or "").strip())
        urlsplit(whole)
        return whole if address else ""
    except ValueError:
        return ""


def count(text: str) -> int:
    """Runs of characters between spaces that hold at least one letter or digit."""
    return sum(1 for word in text.split() if re.search(r"\w", word))


def minutes(words: int) -> int:
    return max(1, math.ceil(words / WORDS_A_MINUTE))


def length(words: int) -> str:
    time = minutes(words)
    return "1 minute" if time == 1 else f"{time} minutes"


def within(ours: int, theirs: int, share: float = 0.02) -> bool:
    return abs(ours - theirs) <= share * theirs


def file_name(order: int, title: str) -> str:
    """'07 The price of a bridge.epub': letters, digits and spaces, 60 characters with the ending."""
    text = unicodedata.normalize("NFKD", title.translate(PLAIN))
    text = "".join(c for c in text if not unicodedata.combining(c))
    text = squeeze(re.sub(r"[^A-Za-z0-9]+", " ", text)) or "Untitled"
    start, room = f"{order:02d} ", NAME_LIMIT - len(".epub")
    name = start + text
    if len(name) > room:
        cut = name[: room + 1].rpartition(" ")[0]
        name = cut if len(cut) > len(start) else name[:room]
    return name + ".epub"


def shorten(text: str, limit: int) -> str:
    if len(text) <= limit:
        return text
    return text[: limit - 1].rpartition(" ")[0].rstrip(",;:.") + "…"
