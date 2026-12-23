"""Reading worksinprogress.co. Everything that depends on how its pages are built is in this file.

One rule holds everywhere: what is taken out of an article leaves a line in the report, and what
might be the author's stays in the text with a note.
"""

import json
import re
from collections.abc import Callable
from dataclasses import dataclass, field
from datetime import date
from urllib.parse import urlsplit

import lxml.etree
import lxml.html

from .body import DRAWINGS, PLAYERS, best_source, tokens
from .fetch import Page
from .record import Record
from .words import count, join, plain, same, scrub, squeeze, tag

SITE = "https://worksinprogress.co"
NAME = "Works in Progress"
LISTS = ("/archive/", "/issues-sitemap.xml", "/post-sitemap.xml")
COLLECTIONS = {"/special-issue/": ("special", "special", "Special issue"),
               "/notes/": ("notes", "notes", "Notes"),
               "/notes-on-progress/": ("notes-on-progress", "notes", "Notes on progress"),
               "/nop/": ("nop", "notes", "More notes")}
NOT_ARTICLES = {"how-to-write-for-works-in-progress", "editor-role", "works-in-progress"}
NOT_PIECES = {"meet viktor"}
OWN_LISTS = re.compile(r"/(issue-\d+|topic/[^/]+|our-authors/[^/]+|archive|special-issue|notes|notes-on-progress|nop)"
                       r"/?")

# Boxes around the article, by the words in their class.
BOXES = {
    "newsletter": {"newsletter", "subscribe", "subscription", "signup", "mailchimp", "substack"},
    "share tools": {"share", "sharing", "sharedaddy", "social", "socials", "translate", "audio"},
    "adverts": {"advert", "adverts", "advertisement", "ad", "ads", "promo", "cta"},
    "other articles": {"related", "recommended"},
    "menus and forms": {"breadcrumb", "breadcrumbs", "cookie", "comments", "pagination"},
}
MENUS = {"nav", "form", "button", "input", "select", "textarea", "dialog"}
CODE = {"script", "style", "template", "link", "meta"}
FOR_LISTENERS = {"sr-only", "screen-reader-text", "visually-hidden", "visuallyhidden"}
SHOWN = ("img", "table", *sorted(PLAYERS | DRAWINGS))  # What is lost with a part beside its words.
TEXT = ("p", "li", "blockquote", "figure", "table", "dl", "pre", "h1", "h2", "h3", "h4", "h5", "h6")
LONG = 40  # Words. The text begins with the first paragraph longer than this and ends with the last.
MONTHS = ["jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"]
MONTH = (r"(jan(uary)?|feb(ruary)?|mar(ch)?|apr(il)?|may|june?|july?|aug(ust)?|sept?(ember)?|oct(ober)?|nov(ember)?|"
         r"dec(ember)?)\.?")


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
    bio: list[str]  # Who the authors are, who drew the pictures, what was corrected: a paragraph each.
    words: int  # In the text as the page has it, counted before anything is rebuilt.
    record: Record


def parse(page: Page):
    """The page's tree. Raises ValueError if it can't be read, or not to its end."""
    charset = re.search(r"charset=([\w-]+)", page.type)
    try:
        parser = lxml.html.HTMLParser(encoding=charset[1] if charset else "utf-8", huge_tree=True)
        doc = lxml.html.document_fromstring(re.sub(rb"[\x00-\x08\x0b\x0c\x0e-\x1f]", b"", page.body), parser=parser)
    except (lxml.etree.ParserError, LookupError) as error:
        raise ValueError(f"the page can't be read: {error}") from error
    if any(error.type_name == "ERR_RESOURCE_LIMIT" for error in parser.error_log):
        raise ValueError("the page has too many elements inside each other to be read to its end")
    return scrub(doc)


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
    found = [join(page.url, loc.text) for loc in root.iter("{*}loc") if tag(loc.getparent()) in ("url", "sitemap")]
    return list(filter(None, found))


def links(page: Page) -> list[str]:
    return list(filter(None, (join(page.url, a.get("href")) for a in parse(page).iter("a"))))


def collections(addresses: list[str]) -> list[Collection]:
    """The collections among these addresses: issues from the newest, then the special issue and the notes."""
    numbers = {match[1] for url in addresses if (match := re.fullmatch(r"/issue-(\d+)/?", urlsplit(url).path))}
    found = [Collection(number, "issue", f"Issue {int(number)}", str(int(number)), f"{SITE}/issue-{number}/")
             for number in sorted(numbers, key=int, reverse=True)]
    return found + [Collection(key, kind, label, "", SITE + path) for path, (key, kind, label) in COLLECTIONS.items()]


def listed(page: Page, skipped: Callable[[str], None] = lambda title: None) -> list[Listed]:
    """The articles on a collection page, in the page's order. The first is the lead.

    `skipped` is called with the title of every card that links to no article.
    """
    doc = parse(page)
    found, seen = [], set()
    for card in doc.xpath("//main//article") or doc.xpath("//article"):
        heading = next(iter(card.xpath(".//h3") or card.xpath(".//h2") or card.xpath(".//h1")), None)
        addresses = [join(page.url, a.get("href")) for a in card.iter("a")]
        url = next((address for address in addresses if slug(address)), "")
        if heading is None or slug(url) in seen or plain(heading).lower() in NOT_PIECES:
            continue
        if not url:
            if not any(address.rstrip("/").endswith(tuple(NOT_ARTICLES)) for address in addresses):
                skipped(plain(heading))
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
    """The address of the rest of this same list, such as /notes/page/2/, or an empty string.

    A next issue is another list, and an arrow of a slide show has no address of its own.
    """
    def place(address: str) -> tuple[str, int]:
        parts = urlsplit(address)
        number = re.search(r"/page/(\d+)/?$", parts.path) or re.search(r"(?:^|&)(?:page|paged)=(\d+)", parts.query)
        return re.sub(r"/page/\d+/?$", "", parts.path).rstrip("/"), int(number[1]) if number else 1

    here = place(page.url)
    for address in parse(page).xpath("(//link[@rel='next'] | //a[@rel='next'] | //a[contains(@class, 'next')])/@href"):
        there = place(join(page.url, address))
        if there[0] == here[0] and there[1] == here[1] + 1:
            return join(page.url, address)
    return ""


def authors(node, known: list[str] | None = None) -> tuple[list[str], object]:
    """The names after "Words by", and the smallest element that holds them.

    A sentence can start with these words too. So the line must be short, and link to an author or
    hold one of the `known` names. Without known names, a short line that isn't a sentence will do.
    """
    def starts(element) -> bool:
        return tag(element) != "" and re.match(r"words by\s*:?\s*\w", plain(element).lower()) is not None

    for line in filter(starts, node.iterdescendants()):
        text = plain(line)
        if any(map(starts, line)) or count(text) > 40:
            continue  # There is a smaller one inside, or it is a paragraph.
        links = [a for a in line.iter("a") if plain(a)]
        names = [plain(a) for a in links if "author" in a.get("href", "")]
        if not names and (any(name in text for name in known) if known else not text.endswith((".", "?", "!"))):
            names = [plain(a) for a in links] or re.split(
                r"\s*(?:,|&|\band\b)\s*", re.sub(r"(?i)^words by\s*:?\s*", "", text))
        if any(names):
            return list(dict.fromkeys(filter(None, names))), line
    return [], None


def article(page: Page, known: Listed) -> Article:
    """An article's parts, with the boxes around it taken away. Raises ValueError if there is no text."""
    doc, record = parse(page), Record()
    main = next((max(found, key=lambda part: count(plain(part))) for name in ("main", "article", "body")
                 if (found := list(doc.iter(name)))), None)
    if main is None:
        raise ValueError("the page has no text")
    if tag(main) != "main":
        record.note("the page doesn't mark its main part, so menus may be in the text")
    published = dated(doc)
    lists = noted(main)
    clear(main, page.url, record)

    heading = title_in(main, known.title)
    title = known.title if heading is None else lift(heading, "title", record)
    if not title:
        title = slug(known.url).replace("-", " ").capitalize()
        record.note("the page has no title, so this one comes from its address")
    names, byline = authors(main, known.authors)
    start = standfirst_in(main, known.standfirst, byline)
    standfirst = known.standfirst if start is None else lift(start, "standfirst", record)
    if byline is not None:
        text = lift(byline, "byline", record)
        for part in ("words by", *names):
            text = re.sub(re.escape(part), "", text, count=1, flags=re.IGNORECASE)
        if count(re.sub(r"\band\b", "", text)):
            record.drop("beside the author's name", squeeze(text))
    names = names or known.authors
    bio = [text for part in bios(main, names) for text in paragraphs(part, record)]
    published = labels(main, page.url, published, record)
    beside(main, lists, record)
    raise_headings(main, lists, record)
    words = count(plain(main))
    if not words:
        raise ValueError("the page has no text")
    if not published:
        raise ValueError("the page gives no date, and the last page of an article must show one")
    return Article(title, standfirst, names, published, main, bio, words, record)


def lift(element, name: str, record: Record) -> str:
    """The words of a part that gets its own place in the EPUB. Pictures in it are left out."""
    text = plain(element)
    record.drop(f"beside the {name}", others=shown(element))
    element.drop_tree()
    return text


def end_sentence(element) -> None:
    """Put a full stop after its last word, if nothing stands there."""
    texts = [text for text in element.xpath(".//text()") if text.strip()]
    if texts and re.search(r"\w[’”)]*$", texts[-1].rstrip()):
        last = texts[-1]
        setattr(last.getparent(), "tail" if last.is_tail else "text", last.rstrip() + ".")


def paragraphs(element, record: Record) -> list[str]:
    """The same for a part of several paragraphs."""
    parts = [plain(p) for p in element.iter("p")]
    whole = lift(element, "biography", record)
    return parts if " ".join(parts) == whole else [whole]


def shown(element) -> int:
    return sum(1 for _ in element.iter(*SHOWN))


def noted(main) -> list:
    """Make the notes lists, and the numbers in the text links to them. On the page they are buttons and boxes.

    Returns the lists.
    """
    places = {element.get("id") for element in main.iterdescendants("*")}
    for button in main.iter("button"):
        if button.get("data-jump-to") in places:
            button.tag = "a"
            button.set("href", f"#{button.get('data-jump-to')}")
    lists = []
    for item in list(main.iterdescendants("*")):
        marks = tokens(item)
        if not ({"references", "item"} <= marks or {"endnotes", "note"} <= marks and "number" not in marks):
            continue
        for part in item.xpath("./*[contains(@class, 'index') or contains(@class, 'number')]"):
            if len(plain(part)) <= 4:  # The class of a note's text can say number too.
                part.drop_tree()
        item.tag, item.getparent().tag = "li", "ol"
        if item.getparent() not in lists:
            lists.append(item.getparent())
    for notes in lists:
        title = notes.getprevious()
        if title is None or "title" not in tokens(title):
            title = lxml.html.Element("h2")
            title.text = "Notes"
            notes.addprevious(title)
        title.tag = "h2"
    return lists


def bold_lines(main) -> list:
    """Short lines in bold between paragraphs, which some articles have for headings.

    They are not if one of them is long, such as the questions of an interview.
    """
    lines = [p for p in main.iter("p") if tag(p.getparent()) not in TEXT and plain(p) and
             not "".join(p.xpath(".//text()[not(ancestor::strong or ancestor::b)]")).strip()]
    if any(count(plain(line)) > 12 for line in lines):
        return []

    def alone(line) -> bool:
        above, below = line.getprevious(), line.getnext()
        return (above is not None and above not in lines and not re.fullmatch("h[1-6]", tag(above)) and
                below is not None and below not in lines)

    return [line for line in lines if alone(line) and not plain(line).endswith((".", ",", ":", ";"))]


def raise_headings(main, lists: list, record: Record) -> None:
    """Make the first level of heading that the text uses the first level of the EPUB, whichever it is."""
    titles = [notes.getprevious() for notes in lists]
    used = [h for h in main.iter("h2", "h3", "h4", "h5", "h6") if plain(h) and h not in titles]
    highest = min((h.tag for h in used), default="h2")
    for line in bold_lines(main):
        record.note(f"a line in bold is set as a heading: {plain(line)}")
        line.tag = highest
        lxml.etree.strip_tags(line, "strong", "b")
        used.append(line)
    for heading in used:
        heading.tag = "h2" if heading.tag == highest else "h3"


def clear(main, address: str, record: Record) -> None:
    """Take out scripts, menus and boxes. Nothing that holds a quarter of the page's words is a box."""
    for element in list(main.iter(*CODE, lxml.etree.Comment, lxml.etree.ProcessingInstruction)):
        element.drop_tree()  # These are never on the page.
    for element in list(main.iter("noscript")):
        seen = " ".join(value for image in main.iter("img") if element not in image.iterancestors()
                        for value in image.attrib.values())
        if all(best_source(image) in seen for image in element.iter("img")):
            take(element, "for browsers without scripts", record)
        else:
            element.drop_tag()  # It holds a picture that is nowhere else.
    for player in list(main.iter(*PLAYERS)):
        record.drop("shown when a player can't play", plain(player), sum(1 for _ in player.iter("img")))
        player[:] = list(player.iter("source"))
        player.text = None
    limit = count(plain(main)) / 4
    for form in list(main.iter("form")):
        take(around(form, main, min(60, limit)), "newsletter", record, limit)
    for element in list(main.iterdescendants()):
        if main in element.iterancestors() and tag(element) not in ("", "figure", "img"):  # Not gone with a box.
            reason = box(element, address)
            if reason:
                take(element, reason, record, limit)
    for title in main.xpath(".//figcaption//*[contains(@class, 'title')]"):
        if plain(title) == "Image":
            for before in title.xpath("../preceding-sibling::*[1]"):
                end_sentence(before)  # The credit follows on the same line.
            take(title, "labels", record)  # What the site's editor calls every picture.
    for element in main.iterdescendants():
        hidden = "hidden" in element.attrib or re.search(r"display:\s*none", element.get("style", ""))
        if hidden and plain(element):
            record.note(f"kept, though the page hides it: {start_of(element)}")
    for element in list(main.iter(*DRAWINGS)):
        name = element.get("aria-label") or " ".join(plain(part) for part in element.iter("title"))
        record.drop("a drawing that press can't read", plain(element), 1)
        if any(tag(above) == "figure" for above in element.iterancestors()):
            element.clear(keep_tail=True)
            element.set("alt", name)  # The text says that a picture is missing here.
        else:
            element.drop_tree()


def take(element, reason: str, record: Record, limit: float = float("inf")) -> None:
    """Take a part out and write down what it was. It stays if it holds `limit` words or more."""
    if count(plain(element)) < limit or not plain(element):
        record.drop(reason, plain(element), shown(element))
        element.drop_tree()
    else:
        record.note(f"kept, though it looks like {reason}: {start_of(element)}")


def start_of(element) -> str:
    text = plain(element).split()
    return " ".join(text[:8]) + (" …" if len(text) > 8 else "")


def around(form, main, limit: float):
    """The box a form stands in, if that box talks about a newsletter. Otherwise the form alone."""
    own = len(plain(form))
    for above in form.iterancestors():
        if above is main or count(plain(above)) >= limit:
            break
        if len(plain(above)) > own and re.search(r"(?i)newsletter|subscri|sign up|inbox", plain(above)):
            return above
    return form


def box(element, address: str) -> str:
    """Why this element isn't part of the article, or an empty string."""
    name = tag(element)
    if name in MENUS:
        return "menus and forms"
    if "substack.com/embed" in element.get("src", ""):
        return "newsletter"
    if name == "article" and any(slug(join(address, link)) for link in element.xpath(".//h3//a/@href")):
        return "other articles"
    if name not in TEXT and set(element.get("class", "").split()) & FOR_LISTENERS and count(plain(element)) <= 12:
        return "only read aloud"
    # The site's scripts fill some boxes. Their class says nothing, but the script's name does: TextSelectionShare.
    script = re.sub(r"([a-z])([A-Z])", r"\1 \2", element.get("component-url", "").rpartition("/")[2].partition(".")[0])
    known = tokens(element) | set(script.lower().split())
    return next((reason for reason, marks in BOXES.items() if known & marks), "")


def order(main) -> dict:
    return {element: place for place, element in enumerate(main.iter())}


def ends(main) -> tuple:
    """The first and the last long paragraph: the text's edges. (None, None) if there is none."""
    long = [p for p in main.iter("p") if count(plain(p)) > LONG]
    return (long[0], long[-1]) if long else (None, None)


def title_in(main, known: str):
    """The heading with the article's title. Another heading of the first level belongs to the text."""
    headings, place, (first, _) = list(main.iter("h1")), order(main), ends(main)
    named = squeeze(main.getroottree().findtext(".//head/title") or "")
    above = [h for h in headings if plain(h) and (first is None or place[h] < place[first])]
    return next((h for h in headings if same(plain(h), known)),
                next((h for h in above if not known or plain(h) in named), None))


def standfirst_in(main, known: str, byline):
    """The paragraph under the title, or None. The list may show the start of the text instead.

    So a paragraph that only begins like the line in the list must stand above the byline.
    """
    line, place, (first, _) = known.rstrip("….").lower(), order(main), ends(main)
    for element in main.iter("p", "h2", "h3", "h4", "div", "span"):
        if not line or not plain(element).lower().startswith(line):
            continue
        if any(tag(child) and plain(child).lower().startswith(line) for child in element):
            continue  # There is a smaller one inside.
        above = byline is not None and place[element] < place[byline] and byline not in element.iter()
        if above or same(plain(element), known) and (first is None or place[element] < place[first]):
            return element
    return None


def bios(main, names: list[str]) -> list:
    """The elements that tell who the author is: marked as such, or the last lines, "Ada Quill is a clerk".

    The site has one part for this, a footnote in the article's footer, which also names the illustrator.
    """
    room = max(120, count(plain(main)) / 4)
    footer = [element for element in main.iterdescendants() if {"footer", "footnote"} <= tokens(element) and
              0 < count(plain(element)) < room]
    if footer:
        return footer
    marked = [element for element in main.iterdescendants() if tokens(element) & {"bio", "biography"} or
              tokens(element) & {"author", "authors"} and element.xpath("self::p | .//p") and
              any(name in plain(element) for name in names)]
    marked = [element for element in marked if 5 <= count(plain(element)) < room and
              not any(above in marked for above in element.iterancestors())]
    if marked or not names:
        return marked
    name = f"({'|'.join(map(re.escape, names))})"
    says = re.compile(rf"{name}((,|,? and) {name})*(, [^,.]{{1,60}},)? (is|are|writes|works)\b")
    last = []
    for p in reversed([p for p in main.iter("p") if plain(p)]):
        if count(plain(p)) > 90 or not says.match(plain(p)):
            break
        last.insert(0, p)
    return last


def labels(main, address: str, published: str, record: Record) -> str:
    """Take out the date, the reading time and links to the magazine's lists around the text.

    Only a line of its own above or below the text can be one of these. Returns the day of
    publication, which is the visible date if the page doesn't give another.
    """
    place, (first, last) = order(main), ends(main)
    for element in list(main.iterdescendants()):
        text = plain(element)
        if not text or count(text) > 12 or main not in element.iterancestors():
            continue
        if any(tag(child) and plain(child) == text for child in element):
            continue  # There is a smaller one inside.
        block = next((part for part in (element, *element.iterancestors()) if tag(part) in TEXT), None)
        if block is not None and (tag(block) not in ("p", "li") or plain(block) != text):
            continue  # Part of a sentence, a caption or a heading.
        above = first is None or place[element] < place[first]
        below = last is None or place[element] > place[last]
        day = written(text)
        links = [join(address, a.get("href")) for a in element.iter("a")]
        ours = same(" ".join(plain(a) for a in element.iter("a")), text) and all(map(own_list, links))
        if day and (day == published or above and not published) or (above or below) and ours or above and (
                tag(element) == "time" or re.fullmatch(r"(?i)(\d+ ?)?min(ute)?s?( read)?", text)):
            published = published or day
            record.drop("labels", text)
            element.drop_tree()
    return published


def own_list(address: str) -> bool:
    parts = urlsplit(address)
    ours = parts.netloc.removeprefix("www.") == urlsplit(SITE).netloc.removeprefix("www.")
    return ours and OWN_LISTS.fullmatch(parts.path) is not None


def beside(main, expected: list, record: Record) -> None:
    """Write down what stays in the EPUB although it doesn't stand with most of the text.

    The site's picture above the title and the `expected` lists of notes are part of every article.
    """
    node, whole = main, count(plain(main))
    while node is not None:
        inner = next((child for child in node if tag(child) not in ("", *TEXT) and
                      count(plain(child)) >= 0.9 * whole > 0), None)
        for child in node if inner is not None else []:
            if child is inner or not tag(child) or "hero" in tokens(child) or any(part in expected for part in child.iter()):
                continue
            if plain(child) or shown(child):
                record.note(f"kept, beside the main text: {start_of(child) or 'a picture'}")
        node = inner


def dated(doc) -> str:
    """The day it was published, as 2026-03-05, from what the page tells machines. Empty if it doesn't."""
    stated = doc.xpath("//meta[@property='article:published_time']/@content")
    for script in doc.xpath("//script[@type='application/ld+json']/text()"):
        try:
            stated += re.findall(r'"datePublished": "([^"]*)"', json.dumps(json.loads(script)))
        except ValueError:
            continue
    stated += doc.xpath("//main//time/@datetime")
    return next(filter(None, (real(text[:10]) for text in stated)), "")


def real(day: str) -> str:
    try:
        return date.fromisoformat(day).isoformat()
    except ValueError:
        return ""


def written(text: str) -> str:
    """'5th March 2026' or 'Published on March 5, 2026' as 2026-03-05. Empty if the text is anything else."""
    text = re.sub(r"^(published|posted)( on)?:? ", "", text.lower())
    match = re.fullmatch(rf"(?P<d>\d\d?)(st|nd|rd|th)? (?P<m>{MONTH}),? (?P<y>\d{{4}})", text) or \
        re.fullmatch(rf"(?P<m>{MONTH}) (?P<d>\d\d?)(st|nd|rd|th)?,? (?P<y>\d{{4}})", text)
    return real(f"{match['y']}-{MONTHS.index(match['m'][:3]) + 1:02d}-{int(match['d']):02d}") if match else ""
