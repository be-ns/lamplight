"""Writes long EPUBs of invented text that is hard to set: long and short words, dashes, quotes, numbers, links.

python3 test/lampsim/invented.py OUT.epub [--chapters 40] [--seed 1]
"""

import argparse
import random

from lampsim import book

WORDS = """a an as at be but by do for from had has he her him his I if in into is it its me my no nor not of on or our
out over she so than that the their them then there these they this to too under until up upon us was we were what when
where which while who whom why will with without would you your able above across after again against along already
always among answer appear apple arrive autumn balance barley barrel basket because become before begin behind believe
below beneath bridge bright brother building candle careful carpenter carriage ceiling century chapter chimney
circumstance collection comfortable commission community comparison complicated conversation correspondence corridor
courage curiosity curtain daughter daylight deliberate department describe determination different difficult dinner
direction disappear discovery doorway drawer earlier electricity embarrassment engineer enough entirely environment
especially evening everything examination experience extraordinary familiar fifteen floor forgotten fortunate foundation
garden generation gentle government grandmother gravel guard handkerchief handwriting harbor however hundred imagination
immediately important independent influence inhabitants instrument interesting interruption journey kitchen knowledge
laboratory ladder lamplight language laughter leather lighthouse listen luggage machinery management manufacture
marvelous material measurement memory merchant midnight mirror misunderstanding mountain narrow necessary neighborhood
nevertheless notebook nothing observation occasionally opportunity ordinary organization original oughtn't paragraph
particular passenger patience perhaps permanent personality philosophy photograph pocket possibility potato preparation
prescription professor property quarrel quiet railway rather recognize recommendation refrigerator remember
representative responsibility restaurant retirement river satisfaction scissors secretary sentence seventeen shadow
shoulder signature similar sixpence slipper somebody spectacles staircase straight strength stubborn sufficiently
surprise telegraph temperature temporary theater thoroughly thousand through ticket together tomorrow transformation
transportation treasure twilight umbrella unbelievable understanding unfortunately university unnecessary velvet village
vocabulary wander warehouse weather whisper window winter wonderful yesterday""".split()
SHORT = WORDS[:75]
RARE = (
    "twenty-four mother-in-law half-forgotten 1,250 $8.03½ 37° 1871–1914 café naïve Dvořák façade Łódź No. 4711 "
    "W. H. St. O’Dell’s ’tis 3:15 §12 x² £25,000 90% & Straßenbahnhaltestelle un­break­able".split()
)


class Writer:
    def __init__(self, seed):
        self.random = random.Random(seed)
        self.notes = 0

    def word(self):
        roll = self.random.random()
        if roll < 0.02:
            return self.random.choice(RARE).replace("&", "&amp;")
        return self.random.choice(SHORT if roll < 0.52 else WORDS)

    def sentence(self):
        choice = self.random
        words = [self.word() for _ in range(choice.randint(2, 34))]
        for i in range(1, len(words) - 1):
            roll = choice.random()
            if roll < 0.06:
                words[i] += ","
            elif roll < 0.075:
                words[i] += choice.choice((";", ":", "...", "…"))
            elif roll < 0.09:
                words[i : i + 2] = ["", words[i] + "—" + words[i + 1]]
            elif roll < 0.1:
                words[i] += " –"
            elif roll < 0.13:
                words[i] = f"<em>{words[i]}</em>"
            elif roll < 0.14:
                words[i] = f"<strong>{words[i]}</strong>"
            elif roll < 0.145:
                words[i] = f"<em>{words[i][:3]}</em>{words[i][3:]}" if words[i].isalpha() else words[i]
        text = " ".join(filter(None, words))
        text = text[0].upper() + text[1:] + choice.choice("....?!")
        roll = choice.random()
        return f"“{text}”" if roll < 0.15 else f"({text})" if roll < 0.18 else f"‘{text}’" if roll < 0.2 else text

    def paragraph(self, most=9):
        return " ".join(self.sentence() for _ in range(self.random.randint(1, most)))

    def chapter(self, number):
        """About ten pages: every kind of block that the articles and most novels have."""
        parts = [f"<h2>Chapter {number}</h2>", f'<p class="first">{self.paragraph()}</p>']
        for _ in range(self.random.randint(14, 22)):
            roll = self.random.random()
            if roll < 0.08:
                parts.append(f"<h3>{' '.join(self.word() for _ in range(self.random.randint(1, 9)))}</h3>")
                parts.append(f'<p class="open">{self.paragraph()}</p>')
            elif roll < 0.13:
                parts.append(f"<blockquote><p>{self.paragraph(4)}</p><p>{self.paragraph(3)}</p></blockquote>")
            elif roll < 0.18:
                kind = self.random.choice(("ul", "ol"))
                items = "".join(f"<li>{self.paragraph(2)}</li>" for _ in range(self.random.randint(2, 6)))
                parts.append(f"<{kind}>{items}</{kind}>")
            elif roll < 0.21:
                parts.append("<hr/>")
            elif roll < 0.24:
                verses = "<br/>".join(" ".join(self.word() for _ in range(5)) for _ in range(6))
                parts.append(f"<p>{verses}</p>")
            else:
                parts.append(f"<p>{self.paragraph()}</p>")
        return "".join(parts)


CSS = """
p { margin: 0; text-indent: 1em; }
p.first, p.open { text-indent: 0; }
p.first::first-letter { initial-letter: 3; }
h3 { text-align: left; margin: 1em 0 0 0; }
blockquote { margin: 0.5em 1em; }
"""


def write(path, chapters=2, seed=1):
    writer = Writer(seed)
    book(path, f"Invented {seed}", [writer.chapter(i + 1) for i in range(chapters)], css=CSS)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("path")
    parser.add_argument("--chapters", type=int, default=40)
    parser.add_argument("--seed", type=int, default=1)
    options = parser.parse_args()
    write(options.path, options.chapters, options.seed)
