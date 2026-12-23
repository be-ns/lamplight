"""The catalogs the reader shows its shelves from: <source>/.catalog/index.json and <key>.json."""

import json
from pathlib import Path

from . import files
from .words import shorten

VERSION = 2
PIECES, ISSUE_PIECES, BYTES = 2000, 60, 65536
ISSUE_FIELDS = {"key": str, "kind": str, "label": str, "numeral": str, "year": int, "lead": str, "pieces": int}
PIECE_FIELDS = {"file": str, "order": int, "title": str, "title_stack": list, "standfirst": str, "author": str,
                "topic": str, "words": int, "published": str, "added": str, "shelf": str}


def write(source: Path, issues: list[dict]) -> None:
    """Write every issue's file, then the index, so the index never names a file that isn't there.

    Each issue has key, kind, label and numeral, and its pieces in the order they are shown.
    """
    issues = [issue for issue in issues if issue["pieces"]]
    if sum(len(issue["pieces"]) for issue in issues) > PIECES:
        raise ValueError(f"{source.name} has more than {PIECES} pieces")
    index = []
    for issue in issues:
        pieces = issue["pieces"]
        if len(pieces) > ISSUE_PIECES:
            raise ValueError(f"{issue['key']} has more than {ISSUE_PIECES} pieces")
        years = [int(piece["published"][:4]) for piece in pieces if piece["published"]]
        lead = min(pieces, key=lambda piece: piece["order"]) if issue["kind"] != "notes" else pieces[0]
        index.append({**issue, "year": max(years, default=0), "lead": lead["title"], "pieces": len(pieces)})
        files.write(source / ".catalog" / f"{issue['key']}.json", _small(issue["key"], pieces))
    files.write(source / ".catalog" / "index.json", _json({"version": VERSION, "issues": index}))


def _small(key: str, pieces: list[dict]) -> bytes:
    """The issue's file, with shorter standfirsts if it would be too large for the reader."""
    for limit in (600, 300, 200, 100, 0):
        short = [{**piece, "standfirst": shorten(piece["standfirst"], limit) if limit else ""} for piece in pieces]
        data = _json({"version": VERSION, "key": key, "pieces": short})
        if len(data) <= BYTES:
            return data
    raise ValueError(f"the catalog of {key} is larger than {BYTES} bytes")


def _json(value) -> bytes:
    return json.dumps(value, ensure_ascii=False, separators=(",", ":")).encode()
