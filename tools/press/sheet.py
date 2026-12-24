"""The style sheet, the page it is written for, and a check that the firmware knows every rule in it."""

import re

# The reader's text frame in pixels, and its line step: body text is 15 pt, a point is 150/72 pixels.
WIDTH, HEIGHT = 424, 684
LINE = 34
PICTURE_HEIGHT = 640

STYLE = """\
@font-face { font-family: LamplightDisplay; src: url(fonts/Display-Regular.ttf); }
p { margin: 0; text-indent: 1em; }
p.first { text-indent: 0; }
p.first::first-letter { font-family: LamplightDisplay; initial-letter: 3; }
p.open { text-indent: 0; }
h2 { font-size: 0.67em; font-weight: bold; text-transform: uppercase; text-align: left; margin: 1.3em 0 0 0; }
h3 { font-size: 1em; font-weight: bold; text-align: left; margin: 1em 0 0 0; }
h4 { font-size: 1em; font-weight: normal; font-style: italic; text-align: center; margin: 0.5em 0 0 0; }
blockquote { margin: 0.5em 1em; }
div.opener { page-break-after: always; text-align: center; border-top: 3px double; border-bottom: 3px double; }
p.big { font-family: LamplightDisplay; font-size: 2.27em; text-transform: uppercase; text-indent: 0; }
p.mid { font-family: LamplightDisplay; font-size: 1.67em; text-transform: uppercase; text-indent: 0; }
p.small { font-family: LamplightDisplay; font-size: 0.93em; text-transform: uppercase; text-indent: 0; }
p.standfirst { font-style: italic; text-align: center; text-indent: 0; margin: 0.5em 0 0 0; }
p.byline { text-align: center; text-indent: 0; }
p.facts { font-size: 0.8em; text-align: center; text-indent: 0; margin: 0 0 0.3em 0; }
p.caption { font-style: italic; text-align: center; text-indent: 0; }
p.source { text-indent: 0; margin: 0.5em 0 0 0; }
ol.counted { list-style-type: none; }
div.plate { page-break-before: always; page-break-after: always; }
img { width: 100%; }
"""

# What lib/Epub/Epub/css/CssParser.cpp reads. Anything else is skipped by the firmware.
PROPERTIES = set("""
white-space text-align font-style font-weight text-decoration text-decoration-line text-indent
margin margin-top margin-right margin-bottom margin-left padding padding-top padding-right padding-bottom padding-left
width height display direction vertical-align font-size font-family font-variant font-variant-caps text-transform
page-break-before page-break-after break-before break-after float initial-letter list-style-type
border border-top border-right border-bottom border-left border-width border-style
background background-color
""".split())
FONT_FACE = {"font-family", "font-weight", "font-style", "src"}
VALUES = {"display": {"none"}, "float": {"left"}}


def problems(css: str) -> list[str]:
    """Every rule or value in a style sheet that the firmware would ignore."""
    found = []
    css = re.sub(r"/\*.*?\*/", "", css, flags=re.DOTALL)
    for selector, body in re.findall(r"([^{}]+)\{([^{}]*)\}", css):
        selector = " ".join(selector.split())
        face = selector == "@font-face"
        if not face and (selector.startswith("@") or
                         re.search(r"[+~\[*]|:", re.sub(r"::first-(letter|line)\b", "", selector))):
            found.append(f"selector {selector}")
        for line in filter(None, (part.strip() for part in body.split(";"))):
            name, _, value = (part.strip().lower() for part in line.partition(":"))
            if name not in (FONT_FACE if face else PROPERTIES):
                found.append(f"{name} in {selector}")
            elif value not in VALUES.get(name, {value}):
                found.append(f"{name}: {value} in {selector}")
            elif re.search(r"\d(ch|ex|vh|vw|cm|mm|in|pc)\b|calc\(|var\(", value):
                found.append(f"the unit in {name}: {value} in {selector}")
    return found
