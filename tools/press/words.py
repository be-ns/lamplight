"""Words: reading text out of markup, counting it, and naming files."""

import math
import re
import unicodedata

WORDS_A_MINUTE = 230
NAME_LIMIT = 60
# Letters that Unicode does not split into a plain letter and an accent.
PLAIN = str.maketrans({"ø": "o", "Ø": "O", "æ": "ae", "Æ": "AE", "œ": "oe", "Œ": "OE", "ß": "ss", "ł": "l",
                       "Ł": "L", "đ": "d", "Đ": "D", "ð": "d", "þ": "th", "&": " and ", "'": "", "’": "", "‘": ""})
INLINE = {"a", "abbr", "b", "bdi", "bdo", "cite", "code", "data", "del", "dfn", "em", "font", "i", "ins", "kbd",
          "mark", "q", "s", "samp", "small", "span", "strike", "strong", "sub", "sup", "time", "tt", "u", "var", "wbr"}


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


def roman(number: int) -> str:
    out = ""
    for value, letters in ((100, "C"), (90, "XC"), (50, "L"), (40, "XL"), (10, "X"), (9, "IX"), (5, "V"), (4, "IV"),
                           (1, "I")):
        out += letters * (number // value)
        number %= value
    return out
