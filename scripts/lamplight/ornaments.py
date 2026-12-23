"""Draws Lamplight's ornaments and writes them as 1-bit bitmaps to src/lamplight/Ornaments.h.

    python3 scripts/lamplight/ornaments.py [--preview FOLDER]

Original line art on a 64-unit grid, 1.3 units thick. Needs Pillow. Run it again after a change here.
"""

import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw

GRID, STROKE, FINE = 64, 1.3, 0.8
OUT = Path(__file__).resolve().parents[2] / "src/lamplight/Ornaments.h"


def curve(*points, steps=40):
    """A chain of cubic curves: start, then two handles and an end for each."""
    line = [points[0]]
    for i in range(1, len(points), 3):
        (ax, ay), (bx, by), (cx, cy), (dx, dy) = points[i - 1], *points[i : i + 3]
        for step in range(1, steps + 1):
            t = step / steps
            u = 1 - t
            k = (u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t)
            line.append((k[0] * ax + k[1] * bx + k[2] * cx + k[3] * dx, k[0] * ay + k[1] * by + k[2] * cy + k[3] * dy))
    return line


def arc(x, y, rx, ry, start, end, steps=60):
    angles = [math.radians(start + (end - start) * i / steps) for i in range(steps + 1)]
    return [(x + rx * math.cos(a), y + ry * math.sin(a)) for a in angles]


def mirrored(line):
    return [(GRID - x, y) for x, y in line]


def lamp():
    """An oil lamp: flame, glass, burner, bowl with a loop to carry it by, foot."""
    glass = curve((27.5, 5), (27.5, 12), (23.2, 14), (22.6, 21), (22.2, 26), (25, 29), (26.5, 32))
    bowl = curve((26, 36.5), (18, 37), (14.5, 40.5), (16.5, 44), (18.5, 47.6), (25, 49), (29, 49.8))
    foot = curve((29.6, 49.8), (30, 53), (28, 54.5), (23, 55.5), (20.5, 56), (19, 57), (18.6, 59))
    flame = curve((32, 12.5), (33.2, 17), (36.4, 18.6), (36, 23), (35.7, 26.6), (33.6, 27.8), (32, 27.8),
                  (30.4, 27.8), (28.3, 26.6), (28, 23), (27.6, 19), (31.4, 17), (32, 12.5))
    core = curve((32, 21.5), (32.6, 23.2), (33.4, 23.6), (33.2, 25.2), (33, 26.6), (31, 26.6), (30.8, 25.2),
                 (30.6, 23.8), (31.7, 23), (32, 21.5))
    lines = [(part, STROKE) for half in (glass, bowl, foot) for part in (half, mirrored(half))]
    lines += [
        (arc(32, 5, 4.5, 1.3, 0, 360), FINE),
        (flame, STROKE),
        (core, FINE),
        ([(32, 27.8), (32, 32)], STROKE),
        ([(25, 32), (39, 32)], STROKE),
        ([(25, 36.5), (39, 36.5)], STROKE),
        ([(25, 32), (25, 36.5)], STROKE),
        ([(39, 32), (39, 36.5)], STROKE),
        ([(39, 34.2), (43.5, 34.2)], STROKE),
        (arc(45, 34.2, 1.5, 1.8, 0, 360), STROKE),
        (curve((16.2, 42.6), (24, 44.6), (40, 44.6), (47.8, 42.6)), FINE),
        (curve((47.6, 40), (54.5, 37.4), (56, 45.8), (45.2, 46.6)), STROKE),
        ([(18.6, 59), (45.4, 59)], STROKE),
    ]
    lines += [([(x, 33.2), (x, 35.4)], FINE) for x in (28, 30.7, 33.3, 36)]
    for angle, near, far in ((-162, 14.5, 19), (-146, 15.5, 21), (-34, 15.5, 21), (-18, 14.5, 19), (180, 14, 18.5), (0, 14, 18.5)):
        a = math.radians(angle)
        lines.append(([(32 + r * math.cos(a), 21 + r * math.sin(a)) for r in (near, far)], FINE))
    return lines


def leaf(x, y, angle, length, width):
    """An outlined leaf that grows from (x, y)."""
    a = math.radians(angle)

    def place(along, across):
        return (x + along * math.cos(a) - across * math.sin(a), y + along * math.sin(a) + across * math.cos(a))

    return [
        (curve(place(0, 0), place(length * 0.25, w), place(length * 0.7, w), place(length, 0)), STROKE)
        for w in (width, -width)
    ]


def sprig():
    """Two sprigs that meet at a small diamond."""
    stem = curve((27.6, 34), (21, 39), (13, 39), (7.2, 33.2))
    lines = [(stem, STROKE)]
    for at, up, down in ((7, -112, 128), (20, -122, 140)):
        lines += leaf(*stem[at], up, 11.5, 4.4) + leaf(*stem[at + 5], down, 10, 4)
    lines += leaf(*stem[-1], -138, 7.2, 3.1)
    lines += [(mirrored(line), width) for line, width in list(lines)]
    lines.append(([(32, 29.6), (36.4, 34), (32, 38.4), (27.6, 34), (32, 29.6)], STROKE))
    return lines


def moon():
    """A crescent and two stars."""
    outer = arc(29, 32, 21, 21, 62, 298)
    inner = curve(outer[-1], (26, 19), (26, 45), outer[0])
    lines = [(outer, STROKE * 1.5), (inner, STROKE * 1.5)]
    for x, y, r in ((47, 24, 5.4), (54, 41, 3.6)):
        points = [(x + (r if i % 2 == 0 else r * 0.3) * math.cos(math.radians(45 * i - 90)),
                   y + (r if i % 2 == 0 else r * 0.3) * math.sin(math.radians(45 * i - 90))) for i in range(9)]
        lines.append((points, STROKE))
    return lines


# Drawings for the margin of a page, 24 px. A stroke is one pixel there, so these are drawn in
# pixels, 0 to 23, or lines would fall between two of them. They stand on row 23.


def pixels(*lines):
    return [([((x + 0.5) * GRID / 24, (y + 0.5) * GRID / 24) for x, y in line], STROKE) for line in lines]


def boat():
    """A boat with two sails."""
    return pixels([(1, 17), (22, 17), (18, 23), (5, 23), (1, 17)], [(11, 1), (11, 14), (3, 14), (11, 1)],
                  [(14, 4), (14, 14), (20, 14), (14, 4)])


def snail():
    """A snail on its way."""
    shell = [(9 + (1 + 6 * i / 80) * math.cos(math.radians(9 * i + 90)),
              15 + (1 + 6 * i / 80) * math.sin(math.radians(9 * i + 90))) for i in range(81)]
    body = [(1, 23), (15, 23)] + curve((15, 23), (20, 23), (20, 19), (20, 13))
    return pixels(shell, body, [(20, 13), (18, 9)], [(20, 13), (22, 9)])


def cup():
    """A cup that is still hot."""
    bowl = curve((2, 11), (2, 18), (4, 23), (8, 23)) + curve((12, 23), (16, 23), (18, 18), (18, 11)) + [(2, 11)]
    return pixels(bowl, curve((18, 13), (23, 12), (23, 19), (17, 19)), [(7, 8), (6, 6), (8, 4), (7, 2)],
                  [(13, 8), (12, 6), (14, 4), (13, 2)])


def mushroom():
    """A mushroom with two spots."""
    return pixels(arc(11.5, 13, 10.5, 10, 180, 360) + [(1, 13)], [(9, 13), (9, 20), (7, 23), (16, 23), (14, 20), (14, 13)],
                  arc(8, 9, 1.5, 1.5, 0, 360), arc(15, 8, 1.5, 1.5, 0, 360))


def candle():
    """A candle in a holder with a ring."""
    flame = curve((10, 1), (13, 5), (13, 8), (10, 8)) + curve((10, 8), (7, 8), (7, 5), (10, 1))
    return pixels(flame, [(10, 8), (10, 11)], [(7, 20), (7, 11), (13, 11), (13, 20)],
                  [(1, 20), (19, 20), (17, 23), (3, 23), (1, 20)], arc(21, 18, 2, 2, 0, 360))


def bird():
    """A small bird."""
    body = curve((3, 7), (4, 2), (10, 3), (10, 8)) + curve((10, 8), (12, 13), (17, 12), (23, 12))
    belly = curve((23, 12), (18, 19), (14, 19), (10, 19)) + curve((10, 19), (3, 18), (4, 12), (3, 7))
    return pixels(body, belly, [(3, 7), (0, 8), (3, 9)], [(9, 19), (9, 23)], [(13, 19), (13, 23)], [(7, 6), (7, 6)])


def plant():
    """A young plant in a pot."""
    left = curve((11, 11), (6, 11), (3, 9), (2, 4)) + curve((2, 4), (8, 4), (11, 6), (11, 11))
    right = curve((11, 8), (12, 3), (16, 1), (21, 1)) + curve((21, 1), (21, 6), (17, 9), (11, 8))
    return pixels([(4, 15), (18, 15), (16, 23), (6, 23), (4, 15)], [(11, 15), (11, 8)], left, right)


def key():
    """An old key, upright."""
    return pixels(arc(11, 5, 4, 4, 0, 360), [(8, 11), (14, 11)], [(11, 9), (11, 23)], [(11, 22), (16, 22)], [(11, 18), (15, 18)])


MARGIN = (boat, snail, cup, mushroom, candle, bird, plant, key)


def draw(lines, size):
    fine = 8
    scale = size * fine / GRID
    image = Image.new("L", (size * fine, size * fine), 0)
    pen = ImageDraw.Draw(image)
    for line, width in lines:
        # Never thinner than a pixel, or a line falls apart in one bit.
        r = max(width * size / GRID, 1.15) * fine / 2
        points = [(x * scale, y * scale) for x, y in line]
        pen.line(points, fill=255, width=round(2 * r), joint="curve")
        for x, y in points:
            pen.ellipse((x - r, y - r, x + r, y + r), fill=255)
    small = image.resize((size, size), Image.BOX)
    return small.point(lambda v: 255 if v >= 122 else 0)


def rows(image):
    """Cuts the empty rows and columns away. Returns (left, top, width, height, bytes)."""
    left, top, right, bottom = image.getbbox()
    part = image.crop((left, top, right, bottom)).convert("1")
    return left, top, right - left, bottom - top, part.tobytes()


WANTED = (("LAMP_73", lamp, 73), ("LAMP_205", lamp, 205), ("SPRIG_96", sprig, 96), ("MOON_56", moon, 56),
          *((f"{drawing.__name__.upper()}_24", drawing, 24) for drawing in MARGIN))


def main():
    out = [
        "#pragma once",
        "",
        "// Written by scripts/lamplight/ornaments.py. Do not edit.",
        "",
        "#include <cstdint>",
        "",
        "namespace lamplight {",
        "",
        "// A drawing on a square of `size` pixels. Only the part with ink is stored, one bit a pixel, 1 = ink.",
        "struct Ornament {",
        "  uint8_t size, left, top, width, height;",
        "  const uint8_t* bits;",
        "};",
    ]
    for name, drawing, size in WANTED:
        image = draw(drawing(), size)
        if "--preview" in sys.argv:
            image.point(lambda v: 255 - v).save(Path(sys.argv[sys.argv.index("--preview") + 1]) / f"{name}.png")
        left, top, width, height, data = rows(image)
        out += ["", f"inline constexpr uint8_t {name}_BITS[] = {{"]
        out += ["    " + ", ".join(f"0x{b:02X}" for b in data[i : i + 18]) + "," for i in range(0, len(data), 18)]
        out += ["};", f"inline constexpr Ornament {name} = {{{size}, {left}, {top}, {width}, {height}, {name}_BITS}};"]
    names = ", ".join(f"{drawing.__name__.upper()}_24" for drawing in MARGIN)
    out += ["", "// One of these stands at the foot of one page of a piece.",
            f"inline constexpr Ornament MARGIN[] = {{{names}}};"]
    out += ["", "}  // namespace lamplight", ""]
    OUT.write_text("\n".join(out))


if __name__ == "__main__":
    main()
