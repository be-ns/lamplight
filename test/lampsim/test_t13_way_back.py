"""T13: the way back to CrossPoint. The card installer opens at the start with the Down key held, and from Settings.
After three crashes Lamplight stays off. Nothing of Lamplight runs before main.cpp has looked at the Down key.
"""

import json
import pathlib
import re
import shutil
import unittest

from lampsim import Magazine, ReaderCase

SOURCE = pathlib.Path(__file__).resolve().parents[2] / "src/main.cpp"
LOOK = "idle\nwait 800\nshot {0}\ntext {0}\n".format
INSTALLER = "Select firmware file"
START = "idle\nwait 500\n"


class WayBack(ReaderCase):
    def setUp(self):
        super().setUp()
        Magazine(self.card, issues=2, pieces=2)
        (self.card / "crosspoint.bin").write_bytes(b"\xe9" + bytes(5000))

    def row(self, run, shot, text):
        word = next((word for word in run.text(shot) if word["text"] == text), None)
        self.assertIsNotNone(word, f"{text} is not in {run.said(shot)[:300]}")
        return f"tap 240 {word['baseline'] - 6}\n"

    def assertInstaller(self, run, shot):
        said = run.said(shot)
        self.assertIn(INSTALLER, said)
        self.assertIn("crosspoint", said)

    def test_down_key_at_the_start(self):
        # The clean refresh of the start comes first, then the list.
        run = self.run_script(START + "sleep\nwake down\nwait 6000\n" + LOOK("installer"))
        self.assertInstaller(run, "installer")
        self.assertEqual(run.light()[2:], (0, 0))

    def test_down_key_with_damaged_files(self):
        """Whatever is wrong with the files of Lamplight, or with its fonts."""
        lamplight = self.card / ".crosspoint/lamplight"
        lamplight.mkdir(parents=True)
        for name in ("next", "sources", "states", "light", "pace"):
            (lamplight / f"{name}.json").write_text('{"version":1,')
        for font in (self.card / ".fonts").rglob("*.ttf"):
            font.write_bytes(font.read_bytes()[:30000])
        (self.magazine_catalog() / "index.json").write_text("[")
        run = self.run_script(START + "sleep\nwake down\nwait 6000\n" + LOOK("installer"))
        self.assertInstaller(run, "installer")

    def magazine_catalog(self):
        return next(self.card.glob("*/.catalog"))

    def test_settings(self):
        script = START + "tap 440 20\n" + LOOK("settings")
        script += self.row(self.run_script(script), "settings", "Card and connections") + LOOK("card")
        found = self.run_script(script)
        rows = [word for word in found.text("card") if re.search(r"firmware|install", word["text"], re.I)]
        self.assertTrue(rows, found.said("card"))
        run = self.run_script(script + f"tap 240 {rows[0]['baseline'] - 6}\n" + LOOK("installer"))
        self.assertInstaller(run, "installer")

    def crashes(self, count):
        return "".join("crash\n" + LOOK(f"crash{i + 1}") for i in range(count))

    def test_two_crashes(self):
        """The reader says so, and Lamplight goes on."""
        run = self.run_script(START + self.crashes(2) + "tap 240 400\n" + LOOK("home"))
        self.assertIn("System Crash", run.said("crash2"))
        self.assertNotIn("Lamplight is off", run.said("crash2"))
        self.assertIn("Magazine", run.said("home"))

    def test_safe_mode_after_three(self):
        run = self.run_script(
            START + self.crashes(3) + "tap 240 400\n" + LOOK("home") + "tap 240 400\n" + LOOK("library")
        )
        self.assertIn("Lamplight is off, because it did not start three times", run.said("crash3"))
        self.assertIn("Browse Files", run.said("home"))  # CrossPoint's own Home
        self.assertIn("Library", run.said("library"))
        self.assertEqual(run.light()[2:], (0, 0))

    def test_safe_mode_ends(self):
        """After a minute without a crash, the next start is Lamplight again. Before that it isn't."""
        for wait, home in ((20_000, "Browse Files"), (70_000, "Magazine")):
            with self.subTest(wait=wait):
                away = "tap 240 400\nidle\n" + f"wait {wait}\n"
                run = self.run_script(START + self.crashes(3) + away + "sleep\nwake\n" + LOOK("home"))
                self.assertIn(home, run.said("home"))

    def test_a_troubled_start_reads_no_card_font(self):
        """What crashed may be a font file, so safe mode and recovery draw as if the card had none."""
        self.settings(sdFontFamilyName="Literata", uiFontFamilyName="Atkinson Hyperlegible Next")
        script = START + self.crashes(3) + "tap 240 400\nidle\n" + LOOK("home")
        script += "sleep\nwake down\nwait 6000\n" + LOOK("installer")
        run = self.run_script(script)
        kept = json.loads((self.card / ".crosspoint/settings.json").read_text())
        self.assertEqual(kept["sdFontFamilyName"], "Literata")
        self.assertEqual(kept["uiFontFamilyName"], "Atkinson Hyperlegible Next")
        seen = {name: run.shot(name) for name in ("home", "installer")}
        shutil.rmtree(self.card / ".fonts")
        run = self.run_script(script)
        for name, shot in seen.items():
            with self.subTest(shot=name):
                self.assertSameShot(shot, run.shot(name))

    def test_switched_off_keeps_the_light(self):
        """Only a troubled start is dark. Switched off in Settings, the light comes back as in CrossPoint."""
        self.settings(lamplight=0, frontlightOn=1, frontlightRestoreOnWake=1, frontlightBrightness=40)
        run = self.run_script(START + "sleep\nwake\nwait 2000\n" + LOOK("home"))
        self.assertIn("Browse Files", run.said("home"))
        self.assertNotEqual(run.light()[2:], (0, 0))

    def test_the_way_back_in_safe_mode(self):
        run = self.run_script(
            START + self.crashes(3) + "tap 240 400\nidle\nsleep\nwake down\nwait 6000\n" + LOOK("installer")
        )
        self.assertInstaller(run, "installer")


class Source(unittest.TestCase):
    def test_nothing_runs_before_the_down_key(self):
        """In setup(), up to the line that decides about recovery, there is no word of Lamplight."""
        text = SOURCE.read_text()
        setup = text[re.search(r"^void setup\(\)", text, re.M).start() :]
        decided = re.search(r"const bool recoveryFirmwareMode\b[^;]*;", setup)
        self.assertIsNotNone(decided)
        self.assertNotRegex(setup[: decided.end()], r"(?i)lamplight|LAMP_|lamp::")
        # What it starts right after that, it doesn't start in recovery.
        self.assertRegex(setup, r"if \(!recoveryFirmwareMode\) lamplight::bootBegin\(")
        self.assertLess(
            setup.index("if (!recoveryFirmwareMode) lamplight::bootBegin("), setup.index("LAMP_NIGHT.begin(")
        )
