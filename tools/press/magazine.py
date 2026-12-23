"""Reading worksinprogress.co. Everything that depends on how its pages are built is in this file."""

import json
import re
from dataclasses import dataclass, field
from urllib.parse import urljoin, urlsplit

import lxml.etree
import lxml.html

from .body import PLAYERS, tokens
from .fetch import Page
from .words import count, plain, roman, squeeze, tag

SITE = "https://worksinprogress.co"
NAME = "Works in Progress"
LISTS = ("/archive/", "/issues-sitemap.xml", "/post-sitemap.xml")
COLLECTIONS = {"/special-issue/": ("special", "special", "Special issue"),
               "/notes/": ("notes", "notes", "Notes"),
               "/notes-on-progress/": ("notes-on-progress", "notes", "Notes on progress"),
               "/nop/": ("nop", "notes", "Notes on progress, second list")}
NOT_ARTICLES = {"how-to-write-for-works-in-progress", "editor-role", "works-in-progress"}
NOT_PIECES = {"meet viktor"}

# Boxes around the article, by the words in their class or id.
BOXES = {
    "newsletter": {"newsletter", "subscribe", "subscription", "signup", "mailchimp", "substack"},
    "share tools": {"share", "sharing", "sharedaddy", "social", "socials"},
    "adverts": {"advert", "adverts", "advertisement", "ad", "ads", "promo", "banner"},
    "other articles": {"related", "recommended"},
    "menus and forms": {"breadcrumb", "breadcrumbs", "cookie", "comments", "pagination"},
}
MENUS = {"nav", "form", "button", "input", "select", "textarea", "dialog"}
CODE = {"script", "style", "noscript", "template", "link", "meta", "svg", "canvas"}


@dataclass
class Listed:
    """An article as a collection page lists it."""
    url: str
    title: str
    authors: list[str]
    standfirst: str
    topic: str


@dataclass
class Collection:
    key: str
    kind: str
    label: str
    numeral: str
    url: str
    pieces: list[Listed] = field(default_factory=list)


@dataclass
class Article:
    title: str
    standfirst: str
    authors: list[str]
    published: str
    text: object  # The element that holds the text.
    bio: str
    words: int  # In the text as the page has it, counted before anything is rebuilt.
    left_out: dict[str, int] = field(default_factory=dict)  # Words left out, by reason.


def parse(page: Page):
    charset = re.search(r"charset=([\w-]+)", page.type)
    parser = lxml.html.HTMLParser(encoding=charset[1] if charset else "utf-8")
    body = re.sub(rb"[\x00-\x08\x0b\x0c\x0e-\x1f]", b"", page.body)  # Not allowed in XHTML.
    try:
        return lxml.html.document_fromstring(body, parser=parser)
    except (lxml.etree.ParserError, LookupError) as error:
        raise ValueError(f"the page can't be read: {error}") from error


def slug(url: str) -> str:
    """The article's short name when the address is /issue/<slug>/, or an empty string."""
    parts = urlsplit(url)
    match = re.fullmatch(r"/issue/([^/]+)/?", parts.path)
    ours = parts.netloc.removeprefix("www.") in ("", urlsplit(SITE).netloc)
    return match[1] if match and ours and match[1] not in NOT_ARTICLES else ""


def sitemap(page: Page) -> list[str]:
    """Every page address in a sitemap. Picture addresses are not included."""
    try:
        root = lxml.etree.fromstring(page.body, lxml.etree.XMLParser(resolve_entities=False, no_network=True))
    except lxml.etree.XMLSyntaxError as error:
        raise ValueError(f"the sitemap can't be read: {error}") from error
    return [squeeze(loc.text or "") for loc in root.iter("{*}loc") if tag(loc.getparent()) in ("url", "sitemap")]


def links(page: Page) -> list[str]:
    return [urljoin(page.url, a.get("href").strip()) for a in parse(page).iter("a") if a.get("href")]


def collections(addresses: list[str]) -> list[Collection]:
    """The collections among these addresses: issues from the newest, then the special issue and the notes."""
    numbers = {match[1] for url in addresses if (match := re.fullmatch(r"/issue-(\d+)/?", urlsplit(url).path))}
    found = [Collection(number, "issue", f"Issue {int(number)}", roman(int(number)), f"{SITE}/issue-{number}/")
             for number in sorted(numbers, key=int, reverse=True)]
    return found + [Collection(key, kind, label, "", SITE + path) for path, (key, kind, label) in COLLECTIONS.items()]


def listed(page: Page) -> list[Listed]:
    """The articles on a collection page, in the page's order. The first is the lead."""
    doc = parse(page)
    found, seen = [], set()
    for card in doc.xpath("//main//article") or doc.xpath("//article"):
        heading = next(iter(card.xpath(".//h3") or card.xpath(".//h2") or card.xpath(".//h1")), None)
        addresses = [urljoin(page.url, a.get("href", "")) for a in card.iter("a")]
        url = next((address for address in addresses if slug(address)), "")
        if heading is None or not url or slug(url) in seen or plain(heading).lower() in NOT_PIECES:
            continue
        seen.add(slug(url))
        names, byline = authors(card)
        inside = set() if byline is None else set(byline.iter())
        paragraphs = [plain(p) for p in card.iter("p") if p not in inside and byline not in p.iter()]
        topic = next((plain(a) for a, address in zip(card.iter("a"), addresses)
                      if a not in inside and slug(address) != slug(url) and plain(a)), "")
        standfirst = next((text for text in paragraphs if text and text != topic), "")
        found.append(Listed(f"{SITE}/issue/{slug(url)}/", plain(heading), names, standfirst, topic))
    return found


def next_page(page: Page) -> str:
    """The address of the rest of a long list, or an empty string."""
    more = parse(page).xpath("(//link[@rel='next'] | //a[@rel='next'] | //a[contains(@class, 'next')])[1]/@href")
    return urljoin(page.url, more[0]) if more else ""


def authors(node) -> tuple[list[str], object]:
    """The names after "Words by", and the smallest element that holds them."""
    def starts(element) -> bool:
        return tag(element) != "" and re.match(r"words by\s*:?\s*\w", plain(element).lower()) is not None

    line = next((element for element in node.iterdescendants() if starts(element)), None)
    if line is None:
        return [], None
    while (inner := next((child for child in line if starts(child)), None)) is not None:
        line = inner
    named = [a for a in line.iter("a") if plain(a)]
    names = [plain(a) for a in named if "author" in a.get("href", "")] or [plain(a) for a in named]
    if not names:
        names = re.split(r"\s*(?:,|&|\band\b)\s*", re.sub(r"(?i)^words by\s*:?\s*", "", plain(line)))
    return list(dict.fromkeys(name for name in names if name)), line


def article(page: Page, known: Listed) -> Article:
    """An article's parts, with the boxes around it taken away. Raises ValueError if there is no text."""
    doc = parse(page)
    published = date(doc)
    main = next(iter(doc.xpath("//main") or doc.xpath("//article") or doc.xpath("//body")), None)
    if main is None:
        raise ValueError("the page has no text")
    left_out: dict[str, int] = {}
    clear(main, left_out)

    def take(element) -> str:
        text = plain(element)
        remove(element)
        return text

    heading = next(main.iter("h1"), None)
    title = take(heading) if heading is not None else known.title
    names, byline = authors(main)
    if byline is not None:
        remove(byline)
    known_line = known.standfirst.rstrip("….").lower()
    standfirst = known.standfirst
    for paragraph in list(main.iter("p", "h2", "h3", "div")):
        text = plain(paragraph)
        if known_line and text.lower().startswith(known_line) and len(text) < 2 * len(known.standfirst) + 20:
            standfirst = take(paragraph)
            break
    names = names or known.authors
    bio = " ".join(map(take, bios(main, names)))
    for label in labels(main):
        left_out["labels"] = left_out.get("labels", 0) + count(take(label))
    words = count(plain(main))
    if not words:
        raise ValueError("the page has no text")
    return Article(title or known.title, standfirst, names, published, holder(main), bio, words, left_out)


def remove(element) -> None:
    """Take an element out of its page but leave the text that follows it."""
    element.drop_tree()


def clear(main, left_out: dict[str, int]) -> None:
    """Take out scripts, menus and boxes. Nothing that holds a quarter of the page's words is a box."""
    for element in list(main.iter(*CODE)):
        remove(element)
    for element in list(main.iter(lxml.etree.Comment, lxml.etree.ProcessingInstruction)):
        remove(element)
    for player in main.iter(*PLAYERS):  # "Your browser can't play this" is not the author's.
        for child in player.iterdescendants():
            child.text = child.tail = None
        player.text = None
    limit = count(plain(main)) / 4

    def take(element, reason: str) -> None:
        words = count(plain(element))
        if words < limit or not words:
            left_out[reason] = left_out.get(reason, 0) + words
            remove(element)

    for form in list(main.iter("form")):
        box = form
        while box.getparent() is not main and count(plain(box.getparent())) < min(60, limit):
            box = box.getparent()
        take(box, "newsletter")
    for element in list(main.iterdescendants()):
        if main not in element.iterancestors():
            continue  # It went with a box around it.
        reason = next((name for name, marks in BOXES.items() if tokens(element) & marks), "")
        if "substack.com/embed" in element.get("src", ""):
            reason = "newsletter"
        if tag(element) in MENUS:
            reason = "menus and forms"
        if tag(element) == "article" and any(slug(urljoin(SITE, a.get("href", ""))) for a in element.xpath(".//h3//a")):
            reason = "other articles"
        if reason and tag(element) not in ("figure", "img"):
            take(element, reason)


def bios(main, names: list[str]) -> list:
    """The elements that tell who the author is."""
    whole = count(plain(main))
    marked = [element for element in main.iterdescendants() if tokens(element) & {"bio", "biography"} or
              tokens(element) & {"author", "authors"} and element.xpath("self::p | .//p")]
    marked = [element for element in marked if 5 <= count(plain(element)) < max(120, whole / 4) and
              not any(above in marked for above in element.iterancestors())]
    if marked:
        return marked
    last = [p for p in main.iter("p") if plain(p)][-4:]
    return [p for p in last if count(plain(p)) <= 90 and plain(p).startswith(tuple(names))]


def labels(main) -> list:
    """Dates, reading times and links to the issue that stand alone around the text."""
    text = holder(main, 0.9, lambda node: sum(count(plain(p)) for p in node.iter("p", "li")))
    beside = {*text.iter(), *text.iterancestors()}
    found = []
    for element in main.iterdescendants():
        words = plain(element)
        if element in beside or not words or count(words) > 12 or element.getparent() in found:
            continue
        only_links = squeeze(" ".join(plain(a) for a in element.iter("a"))) == words
        if only_links or tag(element) == "time" or re.fullmatch(
                r"(?i)\d+ min(ute)?s?( read)?|(\d+\w* )?[a-z]+ \d{4}", words):
            found.append(element)
    return [element for element in found if not any(above in found for above in element.iterancestors())]


def holder(main, share: float = 0.98, words=lambda node: count(plain(node))):
    """The smallest element that still holds nearly all the words, without what stands around it."""
    whole, node = words(main), main
    while True:
        inner = next((child for child in node if tag(child) and words(child) >= share * whole), None)
        if inner is None or tag(inner) in ("p", "blockquote", "table", "ul", "ol"):
            return node
        node = inner


def date(doc) -> str:
    """The day it was published, as 2026-03-05, or an empty string."""
    stated = doc.xpath("//meta[@property='article:published_time']/@content")
    for script in doc.xpath("//script[@type='application/ld+json']/text()"):
        try:
            stated += re.findall(r'"datePublished": "([^"]*)"', json.dumps(json.loads(script)))
        except ValueError:
            continue
    stated += doc.xpath("//main//time/@datetime")
    return next((text[:10] for text in stated if re.match(r"\d{4}-\d{2}-\d{2}", text)), "")
