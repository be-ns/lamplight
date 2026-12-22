"""press fonts: build the static font files that Lamplight reads from the card.

Day and night share advance widths and kerning, so changing the ink never moves a line.
Sources are the variable fonts from google/fonts (SIL Open Font License).
"""

import urllib.request
from pathlib import Path

from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

BASE = "https://raw.githubusercontent.com/google/fonts/main/ofl/"
SOURCES = {
    "alegreya": ("Alegreya%5Bwght%5D.ttf", "Alegreya-Italic%5Bwght%5D.ttf"),
    "literata": ("Literata%5Bopsz,wght%5D.ttf", "Literata-Italic%5Bopsz,wght%5D.ttf"),
    "atkinsonhyperlegiblenext": (
        "AtkinsonHyperlegibleNext%5Bwght%5D.ttf",
        "AtkinsonHyperlegibleNext-Italic%5Bwght%5D.ttf",
    ),
}
STYLE_BITS = {"Regular": (0x40, 0), "Italic": (0x01, 2), "Bold": (0x20, 1), "BoldItalic": (0x21, 3)}


def fetch(cache: Path, family: str, name: str) -> Path:
    path = cache / f"{family}-{urllib.request.unquote(name)}"
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(BASE + family + "/" + name, timeout=60) as response:
            path.write_bytes(response.read())
    return path


def cut(source: Path, axes: dict) -> TTFont:
    font = instancer.instantiateVariableFont(TTFont(source), axes)
    for tag in ("fpgm", "prep", "cvt ", "cvar", "hdmx", "VDMX", "LTSH", "DSIG", "STAT", "MVAR"):
        if tag in font:
            del font[tag]
    for name in font.getGlyphOrder():
        font["glyf"][name].removeHinting()
    return font


def name_font(font: TTFont, family: str, style: str) -> None:
    bold = style.startswith("Bold")
    fs_selection, mac_style = STYLE_BITS[style]
    font["OS/2"].usWeightClass = 700 if bold else 400
    font["OS/2"].fsSelection = (font["OS/2"].fsSelection & ~0x61) | fs_selection
    font["head"].macStyle = mac_style
    table = font["name"]
    # Keep the copyright and license records; replace only the names.
    table.names = [n for n in table.names if n.nameID not in (1, 2, 3, 4, 6, 16, 17, 21, 22, 25)]
    pretty = style.replace("BoldItalic", "Bold Italic")
    for name_id, value in ((1, family), (2, pretty), (3, f"{family}-{style}"), (4, f"{family} {pretty}"),
                           (6, f"{family}-{style}")):
        table.setName(value, name_id, 3, 1, 0x409)


def fit_to(night: TTFont, day: TTFont) -> None:
    """Center each night outline in the day width, then take the day widths and kerning."""
    order = day.getGlyphOrder()
    if order != night.getGlyphOrder():
        raise ValueError("day and night glyph orders differ")
    glyf, day_width, night_width = night["glyf"], day["hmtx"].metrics, night["hmtx"].metrics
    shift = {name: round((day_width[name][0] - night_width[name][0]) / 2) for name in order}
    for name in order:
        glyph = glyf[name]
        if glyph.isComposite():
            # A component already moved with its own glyph, so apply only the difference.
            for part in glyph.components:
                if hasattr(part, "x"):
                    part.x += shift[name] - shift[part.glyphName]
        elif glyph.numberOfContours > 0:
            glyph.coordinates.translate((shift[name], 0))
    for name in order:
        glyph = glyf[name]
        glyph.recalcBounds(glyf)
        night_width[name] = (day_width[name][0], getattr(glyph, "xMin", 0))
    for tag in ("GPOS", "GDEF"):
        if tag in day:
            night[tag] = day[tag]
    # Line height comes from these, and must not change with the ink.
    for table, fields in (("hhea", ("ascent", "descent", "lineGap")),
                          ("OS/2", ("sTypoAscender", "sTypoDescender", "sTypoLineGap", "usWinAscent", "usWinDescent"))):
        for field in fields:
            setattr(night[table], field, getattr(day[table], field))


def save(font: TTFont, out: Path, family: str, style: str) -> Path:
    name_font(font, family, style)
    folder = out / family
    folder.mkdir(parents=True, exist_ok=True)
    path = folder / f"{family}-{style}.ttf"
    font.save(path)
    return path


def build(out: Path, cache: Path) -> list[Path]:
    made = []
    roman, italic = (fetch(cache, "alegreya", n) for n in SOURCES["alegreya"])
    for source, slant in ((roman, ""), (italic, "Italic")):
        for bold, day_weight, night_weight in ((False, 430, 560), (True, 700, 800)):
            style = ("Bold" if bold else "") + slant or "Regular"
            day = cut(source, {"wght": day_weight})
            night = cut(source, {"wght": night_weight})
            fit_to(night, day)
            made.append(save(night, out, "LamplightNight", style))
            made.append(save(day, out, "LamplightDay", style))
        made.append(save(cut(source, {"wght": 400}), out, "LamplightDisplay", slant or "Regular"))
    for key, family, regular, bold in (
        ("literata", "Literata", {"opsz": 9, "wght": 400}, {"opsz": 9, "wght": 650}),
        ("atkinsonhyperlegiblenext", "Atkinson Hyperlegible Next", {"wght": 400}, {"wght": 700}),
    ):
        for name, slant in zip(SOURCES[key], ("", "Italic")):
            source = fetch(cache, key, name)
            made.append(save(cut(source, regular), out, family, slant or "Regular"))
            made.append(save(cut(source, bold), out, family, "Bold" + slant))
    for key, families in (("alegreya", ("LamplightDay", "LamplightNight", "LamplightDisplay")),
                          ("literata", ("Literata",)),
                          ("atkinsonhyperlegiblenext", ("Atkinson Hyperlegible Next",))):
        text = fetch(cache, key, "OFL.txt").read_bytes()
        for family in families:
            (out / family / "OFL.txt").write_bytes(text)
    return made


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser(description="Build the Lamplight fonts for the reader's card.")
    parser.add_argument("out", type=Path, help="folder to fill, usually .fonts on the card")
    parser.add_argument("--cache", type=Path, default=Path.home() / ".cache/lamplight", help="downloaded sources")
    args = parser.parse_args()
    for path in build(args.out, args.cache):
        print(path)
