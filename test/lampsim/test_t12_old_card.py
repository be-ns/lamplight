"""T12: a card that the unchanged CrossPoint used, with places, Passages, a bookmark and settings. Lamplight loses
nothing of it. LAMPSIM_OLD is the simulator with the unchanged firmware, see README.md.
"""

import json
import os
import re
import unittest
from unittest import mock

import lampsim
from lampsim import NEXT_PAGE, SENTENCES, ReaderCase, book

OLD = os.environ.get("LAMPSIM_OLD")
LOOK = "idle\nwait 800\nshot {0}\ntext {0}\n".format
PREVIOUS_PAGE = "drag 120 400 400 400 150\nidle\nwait 500\n"
GO_HOME = "home_hold\nidle\nwait 1500\n"
LIBRARY = "wait 3000\ntap 240 400\nidle\nwait 1000\n"  # from CrossPoint's Home
CHAPTERS, PARAGRAPHS = 3, 30


def chapter(number):
    """Each sentence has a number, so that a place can be known in any font."""
    parts = []
    for i in range(PARAGRAPHS):
        first = ((number - 1) * PARAGRAPHS + i) * 6
        sentences = (f"{first + k + 1}. {SENTENCES[(first + k) % len(SENTENCES)]}" for k in range(6))
        parts.append(f"<p>{' '.join(sentences)}</p>")
    return f"<h1>Part {number}</h1>{''.join(parts)}"


def sentences(run, shot):
    return [int(number) for number in re.findall(r"\b(\d+)\.", run.said(shot))]


CHOICES = {  # each other than the default of both firmwares
    "sleepTimeoutMinutes": 3,
    "frontlightOn": 1,
    "frontlightBrightness": 79,  # step 19
    "frontlightWarmth": 30,
    "refreshFrequency": 1,
    "showFileExtensions": 0,
    "clockFormat": 1,
}


@unittest.skipUnless(OLD, "LAMPSIM_OLD names no simulator with the unchanged firmware")
class OldCard(ReaderCase):
    def setUp(self):
        """Two books that are begun, and a Passage and a bookmark in the first."""
        super().setUp()
        for name in ("The long road", "Salt"):
            book(self.card / f"Books/{name}.epub", name, [chapter(n + 1) for n in range(CHAPTERS)])
        self.settings(**CHOICES)
        first = LIBRARY + "tap 240 270\nidle\nwait 2000\n" + NEXT_PAGE * 9
        hold = "hold 240 300 900\nidle\nwait 500\n"
        words = self.old(first + hold + "text held\nshot held\n").text("held")
        clip, mark = (next(word for word in words if word["text"] == name) for name in ("Clip", "Bookmark"))
        tap = "tap {0} {1}\nidle\nwait 1500\n".format
        first += hold + tap(clip["x"] + 10, clip["baseline"] - 5)
        first += hold + tap(mark["x"] + 10, mark["baseline"] - 5) + LOOK("first")
        second = LIBRARY + "tap 240 270\nidle\nwait 2000\n" + NEXT_PAGE * 14 + "wait 3000\n" + LOOK("second")
        self.before = self.old(first + "home\nidle\n" + second + "sleep\n")
        self.names = [self.before.json(".crosspoint/recent.json")["books"][i]["title"] for i in (1, 0)]
        self.assertEqual(set(self.names), {"The long road", "Salt"})
        # The question of Lamplight's first start, about gray letters, counts as answered.
        saved = self.before.json(".crosspoint/settings.json") | {"grayAsked": 1}
        with self.card_image() as files:
            files.replace(".crosspoint/settings.json", json.dumps(saved).encode())

    def old(self, script):
        with mock.patch.object(lampsim, "LAMPSIM", OLD):
            return self.run_script(script)

    def test_places(self):
        """The book that was open is open. The other one is in Books, and opens where it was."""
        script = "wake\n" + LOOK("start") + GO_HOME + LOOK("home") + "tap 240 740\n" + LOOK("books")
        script += "tap 240 {0}\nidle\nwait 1500\n".format(170 if self.names[0] == "Salt" else 280) + LOOK("other")
        run = self.run_script(script, "--continue")
        self.assertIn("CONTINUE " + self.names[1], run.said("home"))
        for old, new in (("second", "start"), ("first", "other")):
            with self.subTest(book=old):
                # The old page began in the sentence before the first number on it.
                first = sentences(self.before, old)[0]
                self.assertIn(sentences(run, new)[0], range(first - 8, first + 1))
                self.assertGreaterEqual(sentences(run, new)[-1], first - 1)

    def test_passages_and_bookmarks(self):
        files = self.before.out / "card-changes"
        kept = [
            str(path.relative_to(files)) for path in files.rglob("*") if path.parent.name in ("clippings", "bookmarks")
        ]
        self.assertEqual(len(kept), 2, kept)
        script = LOOK("start") + GO_HOME + "tap 240 740\nidle\nwait 800\n"
        script += "tap 240 {0}\nidle\nwait 1500\n".format(170 if self.names[0] == "Salt" else 280) + LOOK("page")
        script += NEXT_PAGE + LOOK("next")  # the words can be on either
        run = self.run_script("wake\n" + script + PREVIOUS_PAGE + "wait 3000\nsleep\n", "--continue")
        for name in (*kept, "My Clippings.txt"):
            self.assertEqual(run.file(name), self.before.file(name))
        said, ink = run.said("page"), sum(run.shot(name).black() for name in ("page", "next"))
        with self.card_image() as card:
            card.remove(next(name for name in kept if "clippings" in name))
        without = self.run_script("wake\n" + script, "--continue")
        self.assertEqual(without.said("page"), said)
        plain = sum(without.shot(name).black() for name in ("page", "next"))
        self.assertGreater(ink, plain, "the Passage has no mark")

    def test_settings(self):
        """What was chosen stays, also after Lamplight writes the file."""
        change = "drag 240 2 240 300 200\nidle\nwait 800\ntap 240 194\nidle\nwait 1500\ntap 240 600\n" + GO_HOME
        run = self.run_script("wake\n" + LOOK("start") + change, "--continue")
        self.assertEqual(run.light("start"), (25000, 10, 101, 44))  # step 19, a third warm
        saved = run.json(".crosspoint/settings.json")
        self.assertEqual({name: saved[name] for name in CHOICES}, CHOICES | {"frontlightBrightness": 50})

    def test_the_way_back(self):
        """CrossPoint again on a card that Lamplight used: the places are still there."""
        run = self.run_script("wake\n" + NEXT_PAGE * 3 + LOOK("page") + "sleep\n", "--continue")
        with mock.patch.object(lampsim, "LAMPSIM", OLD):
            back = self.run_script("wake\n" + LOOK("page"), "--continue")
        first = sentences(run, "page")[0]
        self.assertIn(sentences(back, "page")[0], range(first - 8, first + 1))
        self.assertGreaterEqual(sentences(back, "page")[-1], first - 1)
