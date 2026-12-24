"""Runs scripts on the simulated reader (tools/simulator). Needs LAMPSIM=<path of the lampsim program>.

LAMPFONTS=<folder that holds .fonts> is the card with the Lamplight fonts, made by `press fonts`.
"""

import json
import os
import pathlib
import shutil
import struct
import subprocess
import tempfile
import unittest
import zipfile
import zlib

LAMPSIM = os.environ.get("LAMPSIM")
FONTS = os.environ.get("LAMPFONTS")
CLOCK = 1_781_000_000  # 9 June 2026


def png(width, height, gray):
    """A gray picture; gray(x, y) gives 0 to 255."""
    rows = b"".join(b"\0" + bytes(gray(x, y) for x in range(width)) for y in range(height))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")
    )


def read_png(path):
    """The rows of one of lampsim's screenshots, as bytes of 0 to 255."""
    data = pathlib.Path(path).read_bytes()
    at, packed, width, height = 8, b"", 0, 0
    while at < len(data):
        (length,), kind = struct.unpack(">I", data[at : at + 4]), data[at + 4 : at + 8]
        body = data[at + 8 : at + 8 + length]
        if kind == b"IHDR":
            width, height, depth, color = struct.unpack(">IIBB", body[:10])
            assert (depth, color) == (8, 0), "lampsim writes 8-bit gray"
        if kind == b"IDAT":
            packed += body
        at += length + 12
    raw = zlib.decompress(packed)
    rows, above = [], bytes(width)
    for y in range(height):
        kind, row = raw[y * (width + 1)], bytearray(raw[y * (width + 1) + 1 : (y + 1) * (width + 1)])
        for x in range(width):
            left = row[x - 1] if x else 0
            corner = above[x - 1] if x else 0
            if kind == 1:
                row[x] = (row[x] + left) & 255
            elif kind == 2:
                row[x] = (row[x] + above[x]) & 255
            elif kind == 3:
                row[x] = (row[x] + (left + above[x]) // 2) & 255
            elif kind == 4:
                guess = left + above[x] - corner
                near = min((abs(guess - left), 0, left), (abs(guess - above[x]), 1, above[x]), (abs(guess - corner), 2, corner))
                row[x] = (row[x] + near[2]) & 255
        above = bytes(row)
        rows.append(above)
    return rows


def book(path, title, chapters, files=None, css="", author="Nobody"):
    """A small EPUB. chapters: HTML bodies. files: more files by name, listed in the manifest."""
    files = dict(files or {})
    kinds = {"png": "image/png", "css": "text/css", "jpg": "image/jpeg"}
    files["style.css"] = css.encode()
    names = [f"c{i}.xhtml" for i in range(len(chapters))]
    items = "".join(f'<item id="c{i}" href="{n}" media-type="application/xhtml+xml"/>' for i, n in enumerate(names))
    items += "".join(
        f'<item id="f{i}" href="{n}" media-type="{kinds[n.rsplit(".", 1)[1]]}"/>' for i, n in enumerate(files)
    )
    spine = "".join(f'<itemref idref="c{i}"/>' for i in range(len(names)))
    links = "".join(f'<li><a href="{n}">Chapter {i + 1}</a></li>' for i, n in enumerate(names))
    path = pathlib.Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as out:
        out.writestr(zipfile.ZipInfo("mimetype"), "application/epub+zip")
        out.writestr(
            "META-INF/container.xml",
            '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
            '<rootfiles><rootfile full-path="o/p.opf" media-type="application/oebps-package+xml"/></rootfiles></container>',
        )
        out.writestr(
            "o/p.opf",
            '<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="u">'
            f'<metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:identifier id="u">{title}</dc:identifier>'
            f"<dc:title>{title}</dc:title><dc:creator>{author}</dc:creator><dc:language>en</dc:language></metadata>"
            '<manifest><item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>'
            f"{items}</manifest><spine>{spine}</spine></package>",
        )
        out.writestr(
            "o/nav.xhtml",
            '<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><body>'
            f'<nav epub:type="toc"><ol>{links}</ol></nav></body></html>',
        )
        for name, data in files.items():
            out.writestr(f"o/{name}", data)
        for name, body in zip(names, chapters):
            out.writestr(
                f"o/{name}",
                '<?xml version="1.0" encoding="utf-8"?><html xmlns="http://www.w3.org/1999/xhtml"><head><title>'
                f'{title}</title><link rel="stylesheet" type="text/css" href="style.css"/></head><body>{body}</body></html>',
            )


class Result:
    def __init__(self, out):
        self.out = pathlib.Path(out)
        self.events = [json.loads(line) for line in (self.out / "events.jsonl").read_text().splitlines()]

    def shot(self, name):
        return read_png(self.out / f"{name}.png")

    def text(self, name):
        return [json.loads(line) for line in (self.out / f"{name}.text.jsonl").read_text().splitlines()]

    def between(self, first, last, kind="refresh"):
        """Events of one type between two shots."""
        at = {e["name"]: i for i, e in enumerate(self.events) if e["type"] == "shot"}
        return [e for e in self.events[at[first] : at[last]] if e["type"] == kind]

    def file(self, path):
        """A file the firmware wrote to the card."""
        return (self.out / "card-changes" / path).read_bytes()


@unittest.skipUnless(LAMPSIM and FONTS, "set LAMPSIM and LAMPFONTS")
class ReaderCase(unittest.TestCase):
    """Each test has a card with the fonts and its own output folder."""

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.card = pathlib.Path(folder.name) / "card"
        self.out = pathlib.Path(folder.name) / "out"
        shutil.copytree(pathlib.Path(FONTS) / ".fonts", self.card / ".fonts")

    def settings(self, **values):
        """A settings file with these choices. Lamplight adds its own defaults at the first start."""
        path = self.card / ".crosspoint" / "settings.json"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(values))

    def assertSameShot(self, first, second):
        # assertEqual would spend minutes on the difference.
        other = sum(a != b for one, two in zip(first, second) for a, b in zip(one, two))
        self.assertEqual(other, 0, "pixels that differ")

    def run_script(self, script, *options):
        if "--continue" not in options:
            shutil.rmtree(self.out, ignore_errors=True)
        path = self.out.parent / "script.lamp"
        path.write_text(script)
        command = [LAMPSIM, "--card", self.card, "--script", path, "--out", self.out, "--first-boot-time", str(CLOCK)]
        done = subprocess.run([*command, *options], capture_output=True, text=True, timeout=600)
        self.assertEqual(done.returncode, 0, done.stdout[-3000:] + done.stderr[-3000:])
        result = Result(self.out)
        self.assertEqual([e for e in result.events if e["type"] in ("error", "firmware_deadlock")], [])
        return result


# Scripts
OPEN_FIRST_BOOK = "idle\ntap 240 418\nidle\ntap 240 200\nidle\nwait 2000\n"
NEXT_PAGE = "drag 400 400 120 400 150\nidle\nwait 500\n"
