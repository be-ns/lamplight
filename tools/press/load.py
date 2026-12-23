"""Copying the card folder to the reader, over USB or Wi-Fi. Nothing on the reader is ever deleted."""

import filecmp
import http.client
import json
import os
import shutil
import uuid
from collections.abc import Callable
from pathlib import Path
from urllib.parse import quote, urlencode

NO_CATALOG = ("The reader can't make the folder {folder} over Wi-Fi. Load once over USB; "
              "after that Wi-Fi works.")


class LoadError(Exception):
    """The reader or the card did not take a file. Running the command again goes on from there."""


def in_order(source: Path) -> tuple[list[Path], list[Path]]:
    """A source's EPUBs and its catalogs, with the index last, so the reader never sees a missing piece."""
    books = sorted(source.rglob("*.epub"))
    return books, sorted((source / ".catalog").glob("*.json"), key=lambda path: (path.name == "index.json", path.name))


def usb(card: Path, target: Path, say: Callable[[str], None] = print) -> None:
    """Copy fonts, EPUBs and catalogs to a mounted card, skipping what is already there."""
    if not target.is_dir():
        raise LoadError(f"{target} is not a folder. Is the reader's card mounted?")
    if target.resolve() == card.resolve():
        raise LoadError("the card folder can't be loaded onto itself")
    paths = sorted(path for path in (card / ".fonts").rglob("*") if path.is_file())
    for source in sorted(folder.parent for folder in card.glob("*/.catalog")):
        books, catalogs = in_order(source)
        paths += books + catalogs
    copied = 0
    for path in paths:
        to = target / path.relative_to(card)
        if to.exists() and filecmp.cmp(path, to, shallow=False):
            continue
        part = to.with_name(to.name + ".part")
        try:
            to.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, part)
            os.replace(part, to)
        except OSError as error:
            raise LoadError(f"{to} can't be written: {error.strerror}") from error
        copied += 1
        say(str(path.relative_to(card)))
    say(f"{copied} files copied, {len(paths) - copied} were already there. Eject the card before you unplug it.")


class Reader:
    """The reader's own web server, as described in docs/webserver-endpoints.md."""

    def __init__(self, host: str):
        self.host = host

    def ask(self, method: str, path: str, body: bytes = b"", kind: str = "") -> tuple[int, str]:
        """One request on its own connection: the reader's server takes one client at a time."""
        line = http.client.HTTPConnection(self.host, timeout=120)
        try:
            line.request(method, path, body or None, {"Content-Type": kind} if kind else {})
            answer = line.getresponse()
            return answer.status, answer.read().decode("utf-8", "replace")
        except (OSError, http.client.HTTPException) as error:
            raise LoadError(f"{self.host} doesn't answer: {error}. Is file transfer open on the reader?") from error
        finally:
            line.close()

    def sizes(self, folder: str) -> dict[str, int]:
        """What is in a folder. A folder that isn't there looks empty."""
        status, text = self.ask("GET", f"/api/files?path={quote(folder)}")
        try:
            return {item["name"]: -1 if item["isDirectory"] else item["size"] for item in json.loads(text)}
        except (ValueError, KeyError, TypeError) as error:
            raise LoadError(f"{self.host} answered {status} for the folder {folder}") from error

    def make_folder(self, parent: str, name: str) -> None:
        if name not in self.sizes(parent):
            status, text = self.ask("POST", "/mkdir", urlencode({"name": name, "path": parent}).encode(),
                                    "application/x-www-form-urlencoded")
            if status != 200:
                raise LoadError(f"the folder {name} was not made: {text}")

    def send(self, path: Path, folder: str) -> str:
        """Upload a file. Returns an empty string, or what the reader said went wrong."""
        mark = uuid.uuid4().hex
        head = (f'--{mark}\r\nContent-Disposition: form-data; name="file"; filename="{path.name}"\r\n'
                "Content-Type: application/octet-stream\r\n\r\n")
        status, text = self.ask("POST", f"/upload?path={quote(folder)}&overwrite=1",
                                head.encode() + path.read_bytes() + f"\r\n--{mark}--\r\n".encode(),
                                f"multipart/form-data; boundary={mark}")
        return "" if status == 200 else text or f"HTTP {status}"


def wifi(card: Path, host: str, say: Callable[[str], None] = print) -> None:
    """Send EPUBs and catalogs to the reader. Files of the same size are skipped: sending a book
    again makes the reader forget the place in it."""
    reader = Reader(host)
    sent = skipped = 0
    for source in sorted(folder.parent for folder in card.glob("*/.catalog")):
        books, catalogs = in_order(source)
        home = f"/{source.name}"
        reader.make_folder("/", source.name)
        if not reader.sizes(f"{home}/.catalog"):
            problem = reader.send(catalogs[0], f"{home}/.catalog")
            if "create file" in problem:  # What it says when the folder is not there.
                raise LoadError(NO_CATALOG.format(folder=f"{home}/.catalog"))
            _must(problem, catalogs[0])
        there: dict[str, dict[str, int]] = {}
        for path in books:
            folder = "/" + path.parent.relative_to(card).as_posix()
            if folder not in there:
                if path.parent != source:
                    reader.make_folder(home, path.parent.name)
                there[folder] = reader.sizes(folder)
            if there[folder].get(path.name) == path.stat().st_size:
                skipped += 1
                continue
            _must(reader.send(path, folder), path)
            sent += 1
            say(str(path.relative_to(card)))
        for path in catalogs:
            _must(reader.send(path, f"{home}/.catalog"), path)
    say(f"{sent} books sent, {skipped} were already there. Fonts only go over USB.")


def _must(problem: str, path: Path) -> None:
    if problem:
        raise LoadError(f"{path.name} was not taken: {problem}")
