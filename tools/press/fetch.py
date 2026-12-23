"""Asking a site for pages: politely, one at a time, and never twice."""

import hashlib
import http.client
import re
import time
import urllib.error
import urllib.request
from dataclasses import dataclass
from pathlib import Path
from urllib.parse import quote, unquote, urldefrag, urlsplit

from . import files
from .words import join

AGENT = "lamplight-press (personal reading copy)"
PAUSE = 2.0
LOST = (30.0, 120.0)  # How long to wait after a connection that broke off without an answer, before asking again.
REFUSED = {401, 403, 429, 451, 503}
GONE = {404, 410}


class Stop(Exception):
    """The site, or the network on the way to it, said no. The whole run ends here."""


class Missing(Exception):
    """One address can't be read. The run goes on. `final` means asking again won't help."""

    def __init__(self, reason: str, final: bool = False):
        super().__init__(reason)
        self.final = final


@dataclass
class Page:
    url: str
    body: bytes
    type: str


def clean(url: str) -> str:
    """An address as it can be asked for: no fragment, and spaces and accents written as %20 and the like."""
    return quote(urldefrag(url)[0], safe="%/:=&?~+!$,;'@()*[]")


class Robots:
    """robots.txt as RFC 9309 reads it: our own group or *, the longest rule wins, * and $ work."""

    def __init__(self, text: str, product: str = "lamplight-press"):
        groups, names, rules, delay = [], [], [], None
        for line in text.splitlines():
            field, colon, value = line.partition("#")[0].partition(":")
            field, value = field.strip().lower(), value.strip()
            if not colon:
                continue
            if field == "user-agent":
                if rules or delay is not None:
                    groups.append((names, rules, delay))
                    names, rules, delay = [], [], None
                names = names + [value.lower().partition("/")[0]]
            elif field in ("allow", "disallow"):
                rules = rules + [(field == "allow", value)]
            elif field == "crawl-delay" and re.fullmatch(r"\d+(\.\d+)?", value):
                delay = float(value)
        groups.append((names, rules, delay))
        ours = [g for g in groups if product in g[0]] or [g for g in groups if "*" in g[0]]
        self.rules = [rule for g in ours for rule in g[1] if rule[1]]
        self.delay = max([g[2] or 0.0 for g in ours], default=0.0)

    def allows(self, url: str) -> bool:
        parts = urlsplit(url)
        path = unquote(parts.path or "/") + ("?" + unquote(parts.query) if parts.query else "")
        best = (0, True)
        for allow, rule in self.rules:
            end = "$" if rule.endswith("$") else ""
            pattern = ".*".join(re.escape(unquote(part)) for part in rule.removesuffix("$").split("*")) + end
            if re.match(pattern, path, re.DOTALL):
                best = max(best, (len(rule), allow))
        return best[1]


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    """A redirect is a new request, with its own pause and its own look at robots.txt."""

    def redirect_request(self, *args):
        return None


class Fetcher:
    """Everything asked of `site` and of the hosts its pictures live on goes through here."""

    def __init__(self, cache: Path, site: str, pause: float = PAUSE):
        self.cache, self.pause = cache, pause
        self.site = urlsplit(site).netloc.removeprefix("www.")
        self.robots: dict[str, Robots] = {}
        self.skipped: dict[str, str] = {}  # Other hosts whose robots.txt can't be read, for this run.
        self.refused_file = cache / "refused.json"
        self.refused = files.read_json(self.refused_file) or {}
        self.last = None
        self.asked = 0
        self.answered = False
        self.opener = urllib.request.build_opener(_NoRedirect)

    def read_robots(self, url: str) -> Robots:
        """robots.txt is read once per run and site, before anything else there, and never from the cache.

        Without an answer there is no way to know what is allowed. On the site itself that ends the run.
        Another host is left alone until the next run.
        """
        parts = urlsplit(url)
        site = f"{parts.scheme}://{parts.netloc}"
        if site in self.skipped:
            raise Missing(self.skipped[site])
        if site not in self.robots:
            address, status, body = site + "/robots.txt", 0, b""
            try:
                for _ in range(5):
                    status, headers, body = self._ask(address)
                    address = clean(join(address, headers.get("Location")))
                    if not 300 <= status < 400 or not address:
                        break
            except Missing as error:
                self.skipped[site] = str(error)
                raise
            if status >= 500:
                reason = f"{site}/robots.txt answered {status}, so there is no way to know what is allowed"
                if self._ours(parts.netloc):
                    raise Stop(f"{reason}.")
                self.skipped[site] = reason
                raise Missing(reason)
            self.robots[site] = Robots(body.decode("utf-8-sig", "replace") if status == 200 else "")
        return self.robots[site]

    def _ours(self, host: str) -> bool:
        return host.removeprefix("www.") == self.site

    def get(self, url: str, fresh: bool = False) -> Page:
        """The page, from the cache if it is there. `fresh` asks the site again, for lists that grow."""
        url = clean(url)
        saved = None if fresh else self._load(url)
        if saved is None:
            saved = self._fetch(url, fresh)
        page, status = saved
        if status in GONE:
            raise Missing(f"HTTP {status}", final=True)
        return page

    def _fetch(self, url: str, fresh: bool) -> tuple[Page, int]:
        """Ask for a page. What a redirect leads to is saved under both addresses."""
        address = url
        for _ in range(5):
            saved = None if fresh or address == url else self._load(address)
            if saved is not None:
                self._save(url, *saved)
                return saved
            if urlsplit(address).scheme not in ("http", "https"):
                raise Missing(f"not a web address: {address[:80]}")
            if not self.read_robots(address).allows(address):
                raise Missing("robots.txt does not allow it", final=True)
            status, headers, body = self._ask(address)
            if status in GONE:
                body = b""
            elif 300 <= status < 400 and headers.get("Location"):
                address = clean(join(address, headers["Location"]))
                continue
            elif status != 200:
                raise Missing(f"HTTP {status}")
            page = Page(address, body, headers.get("Content-Type", ""))
            for name in {url, address}:
                self._save(name, page, status)
            return page, status
        raise Missing("too many redirects")

    def _ask(self, url: str):
        """One request, after the pause. Raises Stop when the answer means we should leave.

        Only a connection that broke off without any answer is tried again, twice and after long waits.
        """
        host = urlsplit(url).netloc
        ours = self._ours(host)
        if not ours and host in self.refused:
            raise Missing(f"{host} refused earlier: {self.refused[host]}")
        delay = max([self.pause] + [r.delay for site, r in self.robots.items() if url.startswith(site + "/")])
        waits = list(LOST) if self.answered else []  # Without any answer yet there may be no network at all.
        while True:
            if self.last is not None:
                time.sleep(max(0.0, self.last + delay - time.monotonic()))
            self.asked += 1
            try:
                status, headers, body = self._answer(url)
                break
            except (OSError, http.client.HTTPException, UnicodeError) as error:
                reason = str(getattr(error, "reason", None) or error) or type(error).__name__
                if "Tunnel connection failed: 4" in reason:  # A proxy on the way refuses the host.
                    self._refuse(host, reason)
                if waits and not isinstance(error, (UnicodeError, http.client.InvalidURL)):
                    time.sleep(waits.pop(0))
                    continue
                if ours:
                    raise Stop(f"{host} can't be reached from here: {reason}") from error
                raise Missing(f"{host} can't be reached: {reason}") from error
            finally:
                self.last = time.monotonic()
        self.answered = True
        if status in REFUSED:
            self._refuse(host, f"HTTP {status} for {url}")
        return status, headers, body

    def _answer(self, url: str):
        """The answer to one request: its status, headers and, if it is a page, the bytes."""
        request = urllib.request.Request(url, headers={"User-Agent": AGENT})
        try:
            answer = self.opener.open(request, timeout=60)
        except urllib.error.HTTPError as error:
            answer = error
        with answer:
            return answer.status, answer.headers, answer.read() if answer.status == 200 else b""

    def _refuse(self, host: str, answer: str) -> None:
        """Stop the run. A picture host that refused is not asked again until refused.json is deleted."""
        self.refused[host] = answer
        files.write_json(self.refused_file, self.refused)
        raise Stop(f"{host} refused: {answer}. Stopped at once; nothing was tried again.")

    def _paths(self, url: str) -> tuple[Path, Path]:
        folder = self.cache / re.sub(r"[^A-Za-z0-9.-]", "-", urlsplit(url).netloc)
        name = hashlib.sha256(url.encode()).hexdigest()[:32]
        return folder / f"{name}.body", folder / f"{name}.json"

    def _save(self, url: str, page: Page, status: int) -> None:
        body, note = self._paths(url)
        files.write(body, page.body)
        files.write_json(note, {"url": url, "final": page.url, "status": status, "type": page.type,
                                "sha256": hashlib.sha256(page.body).hexdigest()})

    def _load(self, url: str) -> tuple[Page, int] | None:
        """A saved page, or None. A damaged one is set aside, and only that one is asked for again."""
        body, note = self._paths(url)
        about = files.read_json(note)
        if about is None or not body.exists():
            return None
        data = body.read_bytes()
        if hashlib.sha256(data).hexdigest() != about.get("sha256"):
            body.replace(body.with_name(body.name + ".bad"))
            return None
        return Page(about["final"], data, about["type"]), about["status"]
