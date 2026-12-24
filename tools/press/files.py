"""Files that are either whole or not there, and folders that only one press uses at a time."""

import fcntl
import json
import os
import subprocess
from contextlib import contextmanager, suppress
from pathlib import Path

SENT = "sent.json"  # On the reader, in .catalog: the SHA-256 of every book that press put there.


def write(path: Path, data: bytes) -> None:
    """Write to a temporary file beside the real one, then rename it into place."""
    path.parent.mkdir(parents=True, exist_ok=True)
    part = path.with_name(path.name + ".part")
    try:
        with open(part, "wb") as out:
            out.write(data)
            out.flush()
            os.fsync(out.fileno())
        os.replace(part, path)
    finally:
        with suppress(OSError):
            part.unlink(missing_ok=True)


def write_json(path: Path, value) -> None:
    write(path, json.dumps(value, ensure_ascii=False, indent=1).encode())


def read_json(path: Path) -> dict | None:
    """The object in the file, or None. A damaged file becomes .bad, so nothing is lost silently."""
    try:
        value = json.loads(path.read_bytes())
        if isinstance(value, dict):
            return value
    except FileNotFoundError:
        return None
    except ValueError:
        pass
    path.replace(path.with_name(path.name + ".bad"))
    return None


def in_order(source: Path) -> tuple[list[Path], list[Path]]:
    """A source's EPUBs and its catalogs, with the index last, so the reader never sees a missing piece.

    Files that start with a dot belong to the computer, such as ._ files on a Mac.
    """
    books = [path for path in sorted(source.rglob("*.epub")) if not path.name.startswith(".")]
    catalogs = [path for path in (source / ".catalog").glob("*.json")
                if not path.name.startswith(".") and path.name != SENT]
    return books, sorted(catalogs, key=lambda path: (path.name == "index.json", path.name))


@contextmanager
def only_one(folder: Path):
    """Hold a folder for this run. Raises BlockingIOError if another press has it. A crash lets go of it."""
    folder.mkdir(parents=True, exist_ok=True)
    with open(folder / ".press.lock", "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


def git_would_take(folder: Path) -> bool:
    """Whether files in this folder could be committed: it is in a repository that does not ignore it."""
    folder = folder.resolve()
    start = next(place for place in (folder, *folder.parents) if place.is_dir())
    if not any((place / ".git").exists() for place in (start, *start.parents)):
        return False
    try:
        done = subprocess.run(["git", "check-ignore", "-q", "--", str(folder / "page")], cwd=start, capture_output=True)
    except OSError:
        return True  # There is no git to ask, so this can't be ruled out.
    return done.returncode != 0
