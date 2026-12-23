"""Files that are either whole or not there."""

import json
import os
from pathlib import Path


def write(path: Path, data: bytes) -> None:
    """Write to a temporary file beside the real one, then rename it into place."""
    path.parent.mkdir(parents=True, exist_ok=True)
    part = path.with_name(path.name + ".part")
    with open(part, "wb") as out:
        out.write(data)
        out.flush()
        os.fsync(out.fileno())
    os.replace(part, path)


def write_json(path: Path, value) -> None:
    write(path, json.dumps(value, ensure_ascii=False, indent=1).encode())


def read_json(path: Path):
    """The file's value, or None. A damaged file becomes .bad, so nothing is lost silently."""
    try:
        return json.loads(path.read_bytes())
    except FileNotFoundError:
        return None
    except ValueError:
        path.replace(path.with_name(path.name + ".bad"))
        return None
