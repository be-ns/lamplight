"""Settings files that CrossPoint wrote, read for the first time by Lamplight."""

import json
import pathlib
import re
import shutil
import unittest

from lampsim import ReaderCase

HEADER = pathlib.Path(__file__).resolve().parents[2] / "src/util/HomeButtonInput.h"
NAMES = re.findall(r"^\s*(\w+),$", re.search(r"enum class HomeButtonAction.*?\};", HEADER.read_text(), re.S)[0], re.M)
KEY = ("homeButtonTapAction", "homeButtonDoubleTapAction", "homeButtonLongPressAction")


class Adoption(ReaderCase):
    def adopt(self, **file):
        self.settings(**file)
        run = self.run_script("idle\nshot home\n")
        return json.loads(run.file(".crosspoint/settings.json"))

    def keys(self, **file):
        got = self.adopt(**file)
        return tuple(NAMES[got[key]] for key in KEY)

    def press(self, *names):
        return dict(zip(KEY, map(NAMES.index, names)))

    def test_an_untouched_home_key_becomes_night(self):
        self.assertEqual(self.keys(**self.press("Home", "ToggleFrontlight", "ReaderMenu")), ("NightLight", "Ignore", "Home"))

    def test_a_file_without_the_home_key_becomes_night(self):
        self.assertEqual(self.keys(lineSpacing=3), ("NightLight", "Ignore", "Home"))
        # The setting before it: 1 is off, 2 a bookmark.
        self.assertEqual(self.keys(longPressMenuFunction=1), ("NightLight", "Ignore", "Home"))
        self.assertEqual(self.keys(longPressMenuFunction=2), ("Home", "ToggleFrontlight", "Bookmark"))

    def test_a_changed_home_key_stays(self):
        for presses in (("Home", "ToggleFrontlight", "Bookmark"), ("NextPage", "Bookmark", "Dictionary")):
            with self.subTest(presses=presses):
                self.assertEqual(self.keys(**self.press(*presses)), presses)

    def paragraphs(self, **file):
        got = self.adopt(**file)
        return got["extraParagraphSpacing"], got["paragraphIndentSpaces"]

    def test_paragraphs_can_always_be_told_apart(self):
        self.assertEqual(self.paragraphs(extraParagraphSpacing=1, paragraphIndentSpaces=2), (0, 5))
        self.assertEqual(self.paragraphs(extraParagraphSpacing=1), (0, 5), "written before the indent was a setting")
        self.assertEqual(self.paragraphs(extraParagraphSpacing=0), (0, 5))
        self.assertEqual(self.paragraphs(extraParagraphSpacing=1, paragraphIndentSpaces=0), (1, 0), "chose space only")
        self.assertEqual(self.paragraphs(extraParagraphSpacing=1, paragraphIndentSpaces=3), (0, 3))

    def test_choices_stay_and_defaults_move(self):
        got = self.adopt(fontSize=18, sdFontFamilyName="Literata", sleepScreen=1)
        self.assertEqual((got["fontSize"], got["sdFontFamilyName"], got["sleepScreen"]), (18, "Literata", 1))
        self.assertEqual((got["hyphenationEnabled"], got["statusBarBattery"]), (1, 0))

    def test_the_old_default_font_moves(self):
        # Up to 1.4 the size was one of four and font 0, Noto Serif, the default.
        def font(**file):
            got = self.adopt(**file)
            return got.get("sdFontFamilyName", ""), got["fontSize"]

        self.assertEqual(font(fontFamily=0, fontSize=1), ("LamplightDay", 15))
        self.assertEqual(font(fontFamily=0, fontSize=3), ("LamplightDay", 18), "a larger size was a choice")
        self.assertEqual(font(fontFamily=0, fontSize=14), ("LamplightDay", 15), "1.5 kept that default")
        self.assertEqual(font(fontFamily=1, fontSize=1)[0], "", "chose Noto Sans")
        self.assertEqual(font(fontFamily=1, fontSize=14), ("LamplightDay", 15), "today's default")
        shutil.copytree(self.card / ".fonts" / "Literata", self.card / ".fonts" / "OpenDyslexic")
        self.assertEqual(font(fontFamily=2, fontSize=1)[0], "OpenDyslexic")
        self.assertEqual(font(fontFamily=0, fontSize=1, sdFontFamilyName="Literata")[0], "Literata")

    def test_it_happens_once(self):
        first = self.adopt(**self.press("Home", "ToggleFrontlight", "ReaderMenu"))
        first.update(self.press("Home", "ToggleFrontlight", "ReaderMenu"), extraParagraphSpacing=1)
        self.settings(**first)
        run = self.run_script("idle\nshot home\n")
        try:
            after = json.loads(run.file(".crosspoint/settings.json"))
        except FileNotFoundError:
            return  # nothing was written: the choices stand
        self.assertEqual([after[key] for key in KEY], [first[key] for key in KEY])
        self.assertEqual(after["extraParagraphSpacing"], 1)


if __name__ == "__main__":
    unittest.main()
