"""Going to sleep: one refresh, a cover that says what is read, then the dark; and waking up."""

import struct
import unittest
import zipfile

from lampsim import ReaderCase, book, png

OPEN = "idle\nwait 500\ntap 240 150\nidle\nwait 2500\n"
NEXT = "tap 400 400\nidle\nwait 1000\n"
SLEEP = "shot page\nsleep\nshot asleep\ntext asleep\n"
WAKE = "wake\nidle\nwait 1500\nshot awake\n"
FAST_STORY = "<p>" + "A low sun moved over the yard, and the shadow of the lamp post went with it. " * 30 + "</p>"

# sleepScreen
DARK, LIGHT, CUSTOM, COVER, COVER_CUSTOM, BLANK = range(6)


def add_cover(path, picture):
    with zipfile.ZipFile(path) as epub:
        files = {name: epub.read(name) for name in epub.namelist()}
    item = b'<manifest><item id="cover" href="cover.png" media-type="image/png" properties="cover-image"/>'
    files["o/p.opf"] = files["o/p.opf"].replace(b"<manifest>", item)
    files["o/cover.png"] = picture
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as epub:
        for name, data in files.items():
            epub.writestr(name, data)


def bmp(width, height, gray):
    """An 8-bit gray BMP."""
    stride = (width + 3) // 4 * 4
    palette = b"".join(bytes((i, i, i, 0)) for i in range(256))
    rows = b"".join(
        bytes(gray(x, y) for x in range(width)).ljust(stride, b"\0") for y in reversed(range(height))
    )
    head = struct.pack("<2sIHHI", b"BM", 1078 + len(rows), 0, 0, 1078)
    return head + struct.pack("<IiiHHIIiiII", 40, width, height, 1, 8, 0, len(rows), 0, 0, 256, 256) + palette + rows


class Sleep(ReaderCase):
    def shelf(self, cover=None, **settings):
        path = self.card / "Books" / "A.epub"
        book(path, "Defending the Light", [FAST_STORY], author="Ada Quill")
        if cover:
            add_cover(path, png(*cover, lambda x, y: x * 255 // cover[0]))
        self.settings(frontlightOn=1, frontlightBrightness=40, **settings)

    def assertOneRefreshThenDark(self, run):
        """From the page to the cover."""
        self.assertEqual(len(run.between("page", "asleep")), 1)
        lights = run.between("page", "asleep", "light")
        self.assertTrue(lights)
        self.assertEqual((lights[-1]["cool"], lights[-1]["warm"]), (0, 0))
        self.assertGreaterEqual(lights[0]["t"], run.between("page", "asleep")[0]["t"])

    def assertSamePage(self, run):
        """The words, not the time that is left under them."""
        self.assertSameShot(run.shot("awake")[:736], run.shot("page")[:736])

    def test_a_typeset_cover_with_one_refresh(self):
        self.shelf()
        run = self.run_script(OPEN + SLEEP + WAKE)
        self.assertOneRefreshThenDark(run)
        self.assertEqual(run.between("page", "asleep")[0]["mode"], "half")
        self.assertSamePage(run)
        cover = run.shot("asleep")
        self.assertEqual(set(cover[30][31:449]), {0})  # the frame
        self.assertEqual({pixel for row in cover for pixel in row}, {0, 255})

    def test_the_cover_does_not_tell_how_far_the_reader_is(self):
        self.shelf()
        run = self.run_script(OPEN + "sleep\nshot first\n" + WAKE + NEXT + SLEEP)
        self.assertTrue(run.shot("awake") != run.shot("page"))
        self.assertSameShot(run.shot("asleep"), run.shot("first"))

    def test_the_real_cover_fills_the_screen_in_four_grays(self):
        self.shelf(cover=(400, 600))
        run = self.run_script(OPEN + SLEEP + WAKE)
        self.assertOneRefreshThenDark(run)
        cover = run.shot("asleep")
        self.assertEqual(len({pixel for row in cover for pixel in row}), 4)
        for row in (cover[0], cover[799]):
            self.assertLess(sum(row[:120]) / 120, 100)  # the dark side of the picture, up to the edges
        self.assertSamePage(run)

    def test_the_dark_page_at_night(self):
        self.shelf(screenInverted=1)
        run = self.run_script(OPEN + SLEEP + WAKE)
        self.assertEqual(run.shot("page")[4][4], 0)
        self.assertOneRefreshThenDark(run)
        self.assertEqual(run.shot("asleep")[4][4], 255)
        self.assertSamePage(run)

    def test_from_a_reader_on_its_side(self):
        self.shelf()
        upright = self.run_script(OPEN + SLEEP).shot("asleep")
        self.shelf(orientation=1)
        run = self.run_script(OPEN + SLEEP)
        self.assertOneRefreshThenDark(run)
        self.assertSameShot(run.shot("asleep"), upright)

    def test_nothing_was_ever_opened(self):
        self.shelf()
        run = self.run_script("idle\nwait 1000\n" + SLEEP + WAKE)
        self.assertOneRefreshThenDark(run)
        # The lamp in the night, without words.
        cover = run.shot("asleep")
        self.assertEqual(run.said("asleep"), "")
        self.assertEqual((cover[150][240], cover[330][240], cover[430][150], cover[590][150]), (0, 0, 255, 255))
        self.assertSameShot(run.shot("awake"), run.shot("page"))

    def test_the_other_sleep_screens_have_one_refresh_too(self):
        (self.card / "sleep.bmp").write_bytes(bmp(480, 800, lambda x, y: 0 if x < 240 else 255))
        for mode in (DARK, LIGHT, CUSTOM, BLANK):
            with self.subTest(sleepScreen=mode):
                # The file is Lamplight's own, or DARK would be CrossPoint's default and not a choice.
                self.shelf(sleepScreen=mode, lamplight=1)
                run = self.run_script(OPEN + SLEEP)
                self.assertOneRefreshThenDark(run)
                shot = run.shot("asleep")
                if mode == CUSTOM:
                    self.assertEqual((shot[400][100], shot[400][400]), (0, 255))
                elif mode == BLANK:
                    self.assertEqual({pixel for row in shot for pixel in row}, {255})
                else:
                    self.assertEqual(shot[30][100], shot[4][4])  # the logo, not Lamplight's frame
                    self.assertEqual(shot[4][4], 0 if mode == DARK else 255)


if __name__ == "__main__":
    unittest.main()
