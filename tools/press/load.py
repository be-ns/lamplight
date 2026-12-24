"""Copying the card folder to the reader, over USB or Wi-Fi. Nothing on the reader is ever deleted."""

import filecmp
import hashlib
import http.client
import json
import os
import shutil
import uuid
from collections.abc import Callable
from contextlib import contextmanager, suppress
from pathlib import Path
from urllib.parse import quote, urlencode

from . import files
from .files import SENT, in_order

NO_CATALOG = ("The reader can't make the folder {folder} over Wi-Fi. Load once over USB; "
              "after that Wi-Fi works.")


class LoadError(Exception):
    """The reader or the card did not take a file. Running the command again goes on from there."""


def usb(card: Path, target: Path, say: Callable[[str], None] = print, any_folder: bool = False) -> None:
    """Copy fonts, EPUBs and catalogs to a mounted card, skipping what is already there."""
    if not target.is_dir():
        raise LoadError(f"{target} is not a folder. Is the reader's card mounted?")
    if card.resolve() in (target.resolve(), *target.resolve().parents):
        raise LoadError("the card folder can't be loaded into itself")
    if not any_folder and not _looks_like_a_card(target):
        raise LoadError(f"{target} doesn't look like the reader's card: it holds files, but no .crosspoint or .fonts "
                        "folder. If it is the right place, add --any-folder.")
    paths = sorted(path for path in (card / ".fonts").rglob("*") if path.is_file() and not path.name.startswith("."))
    sources, copied = sorted(folder.parent for folder in card.glob("*/.catalog")), 0
    for source in sources:
        books, catalogs = in_order(source)
        paths += books + catalogs
    for path in paths:
        if _copy(path, target / path.relative_to(card)):
            copied += 1
            say(str(path.relative_to(card)))
    for source in sources:
        marks = {_name(path, source): _mark(path) for path in in_order(source)[0]}
        with _as_load_error(target):
            files.write_json(target / source.name / ".catalog" / SENT, marks)
    say(f"{copied} files copied, {len(paths) - copied} were already there. Eject the card before you unplug it.")


@contextmanager
def _as_load_error(place: Path):
    try:
        yield
    except OSError as error:
        raise LoadError(f"{place} can't be read or written: {error.strerror or error}") from error


def _looks_like_a_card(target: Path) -> bool:
    """A card the reader or press has used, or an empty one. Computers put hidden files on empty cards."""
    with _as_load_error(target):
        names = {path.name for path in target.iterdir()}
    return bool(names & {".crosspoint", ".fonts"}) or all(
        name.startswith(".") or name == "System Volume Information" for name in names)


def _copy(path: Path, to: Path) -> bool:
    """Copy one file unless the same is there. A copy that fails leaves nothing behind."""
    part = to.with_name(to.name + ".part")
    with _as_load_error(to):
        if to.exists() and filecmp.cmp(path, to, shallow=False):
            return False
        try:
            to.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, part)
            os.replace(part, to)
        finally:
            with suppress(OSError):
                part.unlink(missing_ok=True)
    return True


def _name(path: Path, source: Path) -> str:
    return path.relative_to(source).as_posix()


def _mark(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


class Reader:
    """The reader's own web server, as described in docs/webserver-endpoints.md."""

    def __init__(self, host: str):
        self.host = host

    def ask(self, method: str, path: str, body: bytes = b"", kind: str = "") -> tuple[int, bytes]:
        """One request on its own connection: the reader's server takes one client at a time."""
        line = http.client.HTTPConnection(self.host, timeout=120)
        try:
            line.request(method, path, body or None, {"Content-Type": kind} if kind else {})
            answer = line.getresponse()
            return answer.status, answer.read()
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
                raise LoadError(f"the folder {name} was not made: {text.decode(errors='replace')}")

    def get(self, path: str) -> bytes | None:
        """A file on the reader, or None if it can't be had."""
        status, data = self.ask("GET", f"/download?path={quote(path)}")
        return data if status == 200 else None

    def marks(self, home: str) -> dict[str, str]:
        """What press wrote down on the reader about the books there."""
        try:
            return dict(json.loads(self.get(f"{home}/.catalog/{SENT}") or b"{}"))
        except (ValueError, TypeError):
            return {}

    def send(self, name: str, data: bytes, folder: str) -> str:
        """Upload a file. Returns an empty string, or what the reader said went wrong."""
        mark = uuid.uuid4().hex
        head = (f'--{mark}\r\nContent-Disposition: form-data; name="file"; filename="{name}"\r\n'
                "Content-Type: application/octet-stream\r\n\r\n")
        status, text = self.ask("POST", f"/upload?path={quote(folder)}&overwrite=1",
                                head.encode() + data + f"\r\n--{mark}--\r\n".encode(),
                                f"multipart/form-data; boundary={mark}")
        return "" if status == 200 else text.decode(errors="replace") or f"HTTP {status}"


def wifi(card: Path, host: str, say: Callable[[str], None] = print) -> None:
    """Send EPUBs and catalogs to the reader. Books it already has are skipped: sending one again
    makes the reader forget the place in it.

    The size alone doesn't tell, because a corrected number doesn't change it. So press leaves a list
    of what it sent. A book of the same size that isn't on the list is read back once and compared.
    """
    reader = Reader(host)
    sent = skipped = 0
    for source in sorted(folder.parent for folder in card.glob("*/.catalog")):
        books, catalogs = in_order(source)
        home, first = f"/{source.name}", catalogs[0]
        reader.make_folder("/", source.name)
        if not reader.sizes(f"{home}/.catalog"):
            problem = reader.send(first.name, first.read_bytes(), f"{home}/.catalog")
            if "create file" in problem:  # What it says when the folder is not there.
                raise LoadError(NO_CATALOG.format(folder=f"{home}/.catalog"))
            _must(problem, first.name)
        there: dict[str, dict[str, int]] = {}
        known, marks = reader.marks(home), {}
        for path in books:
            folder, data = "/" + path.parent.relative_to(card).as_posix(), path.read_bytes()
            if folder not in there:
                if path.parent != source:
                    reader.make_folder(home, path.parent.name)
                there[folder] = reader.sizes(folder)
            name = _name(path, source)
            marks[name] = _mark(path)
            if there[folder].get(path.name) == len(data) and (
                    known.get(name) == marks[name] or reader.get(f"{folder}/{path.name}") == data):
                skipped += 1
                continue
            _must(reader.send(path.name, data, folder), path.name)
            sent += 1
            say(str(path.relative_to(card)))
        if marks != known:
            _must(reader.send(SENT, json.dumps(marks).encode(), f"{home}/.catalog"), SENT)
        for path in catalogs:
            _must(reader.send(path.name, path.read_bytes(), f"{home}/.catalog"), path.name)
    say(f"{sent} books sent, {skipped} were already there. Fonts only go over USB.")


def _must(problem: str, name: str) -> None:
    if problem:
        raise LoadError(f"{name} was not taken: {problem}")
