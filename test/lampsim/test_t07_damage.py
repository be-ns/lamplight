"""T7: damaged files, a full card, no card, no clock. Home opens each time, places and Passages survive, and the
reader says what happened."""

import io
import json
import re
import shutil
import subprocess

from PIL import Image

from card_image import card_taken_out
from lampsim import LAMPSIM, NEXT_PAGE, Magazine, Result, book, known, png, prose
from measure import ScreenCase

HOME = "idle\nwait 500\n"
LOOK = "idle\nwait 800\nshot {0}\ntext {0}\n".format
CONTINUE = "tap 240 150\nidle\nwait 1500\n"
GO_HOME = "home_hold\nidle\nwait 3000\n"
SLEEP = "sleep\n"
FIRST_PAGE = HOME + CONTINUE + NEXT_PAGE


class DamageCase(ScreenCase):
    def setUp(self):
        super().setUp()
        self.magazine = Magazine(self.card, issues=3, pieces=3)
        self.first = self.card / self.magazine.path("03", 1)[1:]

    def assertHome(self, run, shot, title="The price of a bridge"):
        said = run.said(shot)
        self.assertIn(title, said)
        for word in ("NEXT", "Magazine", "Books", "Lessons", "Settings"):
            self.assertIn(word, said)


class Books(DamageCase):
    def damaged(self):
        data = self.first.read_bytes()
        noise = bytes((i * 73 + i // 251) % 256 for i in range(6000))
        yield "empty", b""
        yield "cut in half", data[: len(data) // 2]
        yield "without its end", data[:-200]
        yield "noise", noise
        yield "a page of noise in it", data[:900] + noise[:300] + data[1200:]

    def test_home_opens_and_the_other_pieces_do(self):
        for name, data in self.damaged():
            with self.subTest(file=name):
                self.first.write_bytes(data)
                close = "tap 240 20\nidle\nwait 500\n"  # the sentence on Home, or nothing where there is none
                other = "tap 240 480\nidle\nwait 1500\n"
                script = HOME + CONTINUE + GO_HOME + LOOK("home") + close + other + LOOK("other")
                run = self.run_script(script)
                self.assertHome(run, "home", "NEXT")
                self.assertNotIn("Magazine", run.said("other"))

    def test_the_reader_says_that_a_book_is_damaged(self):
        self.first.write_bytes(self.first.read_bytes()[:700])
        looks = "".join(f"wait 400\ntext s{i}\n" for i in range(10))
        run = self.run_script(HOME + LOOK("before") + "tap 240 150\n" + looks)
        said = {run.said(f"s{i}").replace("Indexing", "").strip() for i in range(10)}
        self.assertTrue(said - {run.said("before")}, "nothing but Home was shown")

    def opens_with_picture(self, name, data):
        """The text goes on around it."""
        picture = f'<p><img src="{name}" alt="A lamp"/></p>'
        book(self.first, "A lamp", [prose(1) + picture + prose(6, start=3)], {name: data})
        script = HOME + CONTINUE + LOOK("page") + NEXT_PAGE + LOOK("more") + GO_HOME + LOOK("home")
        run = self.run_script(script, timeout=20)
        said = run.said("page") + run.said("more")
        self.assertIn("The keeper trimmed the wick", said)
        self.assertIn("By morning the frost", said)
        self.assertHome(run, "home", "The price")

    @known("Q14")
    def test_a_cut_png(self):
        self.opens_with_picture("a.png", png(300, 200, lambda x, y: 0)[:90])

    def test_damaged_pictures(self):
        whole = png(300, 200, lambda x, y: (x * y) % 251)
        lamp = io.BytesIO()
        Image.linear_gradient("L").save(lamp, "JPEG")
        jpeg = lamp.getvalue()
        for name, data in {
            "whole.png": whole,
            "empty.png": b"",
            "head.png": whole[:20],
            "noise.png": whole[:60] + bytes(range(200)) + whole[260:],
            "whole.jpg": jpeg,
            "cut.jpg": jpeg[: len(jpeg) // 2],
            "noise.jpg": jpeg[:700] + bytes(range(100)) + jpeg[800:],
        }.items():
            with self.subTest(picture=name):
                self.opens_with_picture(name, data)


class Catalog(DamageCase):
    BROKEN = (
        '{"version":2,"key":"03","pieces":[{"file":',
        "",
        "garbage",
        '{"version":99}',
        "[]",
        '{"version":2,"issues":[{}],"pieces":[{}]}',
    )

    def test_broken_catalogs(self):
        """Home and the list of the magazine open, and an article does."""
        for name in ("03", "index"):
            path = self.magazine.folder / ".catalog" / f"{name}.json"
            whole = path.read_text()
            for text in self.BROKEN:
                with self.subTest(file=name, text=text):
                    path.write_text(text)
                    issues = "tap 100 740\n" + LOOK("list") + "home_hold\n"
                    run = self.run_script(HOME + LOOK("home") + issues + HOME + CONTINUE + NEXT_PAGE + LOOK("page"))
                    self.assertHome(run, "home", "NEXT")
                    self.assertIn("WORKS IN PROGRESS", run.said("list"))
                    self.assertIn("The keeper", run.said("page"))
            path.write_text(whole)

    @known("Q12")
    def test_one_broken_issue_does_not_hide_the_others(self):
        (self.magazine.folder / ".catalog/03.json").write_text("")
        run = self.run_script(HOME + "tap 100 740\n" + LOOK("list"))
        self.assertIn("THE NEWEST", run.said("list"))

    def test_no_catalog(self):
        shutil.rmtree(self.magazine.folder / ".catalog")
        script = HOME + LOOK("home") + "tap 100 740\n" + LOOK("list") + "tap 240 180\n" + LOOK("opener") + NEXT_PAGE
        run = self.run_script(script + LOOK("page"))
        self.assertHome(run, "home", "NEXT")
        self.assertIn("15 here", run.said("list"))
        self.assertIn("The keeper trimmed", run.said("page"))


class Fonts(DamageCase):
    def test_fonts(self):
        """Without the fonts, or with half of one, another font stands in."""
        for name in ("missing", "cut"):
            with self.subTest(fonts=name):
                if name == "cut":
                    for file in (self.card / ".fonts").rglob("*Regular.ttf"):
                        file.write_bytes(file.read_bytes()[:20000])
                else:
                    (self.card / ".fonts").rename(self.card.parent / "fonts")
                run = self.run_script(
                    HOME + LOOK("home") + CONTINUE + NEXT_PAGE + LOOK("page") + "home\n" + LOOK("night")
                )
                self.assertIn("The price of a bridge", run.said("home"))
                self.assertIn("NEXT", run.said("home"))
                self.assertIn("The keeper trimmed", run.said("page"))
                self.assertIn("The keeper trimmed", run.said("night"))
                self.assertIsNotNone(run.shot("page").box(28, 40, 452, 700))
                if name == "missing":
                    (self.card.parent / "fonts").rename(self.card / ".fonts")


class OwnFiles(DamageCase):
    """What Lamplight wrote itself."""

    BROKEN = (b'{"version":1,"ch', b"", b"\0" * 300, b'{"version":99}', b'{"version":1,"chosen":7,"items":"x"}')

    def begin(self, more=""):
        return self.run_script(FIRST_PAGE + NEXT_PAGE + LOOK("before") + more + GO_HOME + SLEEP)

    def again(self):
        return self.run_script("wake\n" + HOME + LOOK("home") + CONTINUE + LOOK("page") + "wait 3000\n", "--continue")

    def test_broken_json(self):
        """The file gets the name .bad, and reading goes on at the same page."""
        night = "home\nidle\nwait 2500\nhome\nidle\nwait 2500\n"  # so that light.json is there
        for name in ("next", "sources", "light"):
            for data in self.BROKEN[:3]:
                with self.subTest(file=name, data=data[:20]):
                    before = self.begin(night)
                    with self.card_image() as files:
                        files.replace(f".crosspoint/lamplight/{name}.json", data)
                    page = before.shot("before")
                    run = self.again()
                    self.assertHome(run, "home")
                    self.assertIn("CONTINUE", run.said("home"))
                    self.assertSamePage(page, run.shot("page"))
                    self.assertTrue(run.wrote(f".crosspoint/lamplight/{name}.json.bad"))

    def test_other_versions_and_types(self):
        for data in self.BROKEN[3:]:
            with self.subTest(data=data):
                page = self.begin().shot("before")
                with self.card_image() as files:
                    files.replace(".crosspoint/lamplight/next.json", data)
                run = self.again()
                self.assertHome(run, "home")
                self.assertSamePage(page, run.shot("page"))

    def test_broken_states(self):
        """A dropped piece can come back. The others keep their places."""
        lamplight = self.card / ".crosspoint/lamplight"
        lamplight.mkdir(parents=True)
        for text in ('{"version":1,"items":[{', '{"version":1,"items":[{"path":5,"state":[]},3,null]}'):
            with self.subTest(text=text):
                (lamplight / "states.json").write_text(text)
                page = self.begin().shot("before")
                run = self.again()
                self.assertHome(run, "home")
                self.assertSamePage(page, run.shot("page"))

    def test_crosspoints_files(self):
        for name in ("state", "recent"):
            with self.subTest(file=name):
                page = self.begin().shot("before")
                with self.card_image() as files:
                    files.replace(f".crosspoint/{name}.json", b'{"a":')
                run = self.again()
                self.assertHome(run, "home", "NEXT")
                if name == "state":
                    self.assertSamePage(page, run.shot("page"))
        # The list of recent books is gone, the places are not.
        path = "home_hold\nidle\nwait 800\ntap 100 740\nidle\nwait 500\ntap 240 130\nidle\nwait 500\ntap 240 180\n"
        run = self.run_script(HOME + path + LOOK("page"), "--continue")
        self.assertSamePage(page, run.shot("page"))

    def test_broken_settings(self):
        page = self.begin().shot("before")
        settings = self.card / ".crosspoint/settings.json"
        settings.parent.mkdir(exist_ok=True)
        for text in ("", '{"fontSize":', '{"fontSize":999,"orientation":77,"frontlightBrightness":-4}'):
            with self.subTest(text=text):
                settings.write_text(text)
                run = self.run_script(FIRST_PAGE + NEXT_PAGE + LOOK("page") + GO_HOME + LOOK("home"))
                self.assertHome(run, "home")
                self.assertIsNotNone(run.shot("page").box())
        self.assertIsNotNone(page.box())


class Card(DamageCase):
    def test_full(self):
        """Everything still opens. What was saved before stays, and with room again it goes on."""
        keep = self.keep_words(FIRST_PAGE, (60, 315), (300, 350))
        before = self.run_script(FIRST_PAGE + keep + LOOK("before") + GO_HOME + SLEEP)
        clippings = before.file("My Clippings.txt")
        page = before.shot("before")
        with self.card_image() as files:
            filled = files.fill()
        script = "wake\n" + HOME + LOOK("home") + CONTINUE + LOOK("page") + NEXT_PAGE + LOOK("next") + GO_HOME
        script += "tap 240 480\nidle\nwait 1500\n" + LOOK("new") + GO_HOME + LOOK("home2") + SLEEP
        run = self.run_script(script, "--continue")
        self.assertHome(run, "home")
        self.assertSamePage(page, run.shot("page"))
        self.assertHome(run, "home2")
        self.assertEqual(run.file("My Clippings.txt"), clippings)
        with self.card_image() as files:
            files.make_room(filled)
        run = self.run_script("wake\n" + HOME + CONTINUE + LOOK("page") + NEXT_PAGE + LOOK("on") + SLEEP, "--continue")
        self.assertSamePage(page, run.shot("page"))
        again = self.run_script("wake\n" + LOOK("again"), "--continue")
        self.assertSamePage(run.shot("on"), again.shot("again"))

    @known("Q13")
    def test_the_reader_says_that_the_card_is_full(self):
        keep = self.keep_words(FIRST_PAGE, (60, 315), (300, 350))
        self.run_script(FIRST_PAGE + LOOK("before") + GO_HOME + SLEEP)
        with self.card_image() as files:
            files.fill()
        looks = "".join(f"wait 300\ntext s{i}\n" for i in range(8))
        run = self.run_script(
            "wake\n" + HOME + CONTINUE + NEXT_PAGE + GO_HOME + LOOK("home") + CONTINUE + keep + looks, "--continue"
        )
        said = " ".join(run.said(name) for name in ("home", *(f"s{i}" for i in range(8))))
        self.assertTrue(re.search(r"full|not saved|not kept|no room|could not|failed", said.lower()), "nothing was said")

    def test_taken_out(self):
        """A message instead of Home. With the card back, everything is as it was."""
        page = self.run_script(FIRST_PAGE + NEXT_PAGE + LOOK("before") + GO_HOME + SLEEP).shot("before")
        with card_taken_out(self.out):
            script = self.out.parent / "none.lamp"
            script.write_text(
                "wake\nwait 3000\n" + LOOK("none") + "tap 240 400\nhome\nwait 60000\nkey power 1500\nwait 3000\n"
            )
            command = [LAMPSIM, "--card", self.card, "--script", script, "--out", self.out, "--continue"]
            subprocess.run(command, capture_output=True, timeout=60)  # not 0: there is no card to copy the changes from
        run = Result(self.out)
        self.assertEqual(run.said("none"), "SD card error")
        self.assertEqual([e for e in run.events if e["type"] in ("error", "firmware_deadlock")], [])
        self.assertEqual(run.events[-1]["type"], "sleep")
        run = self.run_script("wake\n" + HOME + LOOK("home") + CONTINUE + LOOK("page"), "--continue")
        self.assertHome(run, "home")
        self.assertSamePage(page, run.shot("page"))


class Clock(DamageCase):
    def test_not_set(self):
        """No date on Home, and everything else as always."""
        script = FIRST_PAGE + LOOK("page") + GO_HOME + LOOK("home") + "tap 100 740\n" + LOOK("issues") + GO_HOME
        run = self.run_script(script + SLEEP + "wake\n" + LOOK("again"), clock=0)
        self.assertHome(run, "home")
        self.assertNotRegex(run.said("home"), r"\b(January|1970|\w+day)\b")
        self.assertIn("THE NEWEST", run.said("issues"))
        self.assertHome(run, "again")

    def test_wrong(self):
        """Years ahead or behind. Nothing that is new or put away gets lost."""
        for clock in (946_684_800, 4_000_000_000):
            with self.subTest(clock=clock):
                run = self.run_script(FIRST_PAGE + GO_HOME + LOOK("home"), clock=clock)
                self.assertHome(run, "home")
                self.assertIsInstance(json.loads(run.file(".crosspoint/lamplight/next.json")), dict)
