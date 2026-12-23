"""The end of a piece: the Finish screen, its passages, and what happens to a finished book.

The codes are read back when the package zxing-cpp is there; else those checks are skipped.
"""

import os
import struct
import unittest

from lampsim import ReaderCase, book, png

try:
    import zxingcpp
    from PIL import Image
except ImportError:
    zxingcpp = None

READ_FIRST = "idle\nwait 500\ntap 240 150\nidle\nwait 2000\n"
NEXT = "tap 400 400\nidle\nwait 500\n"
SHADOW = "A low sun moved over the yard, and the shadow of the lamp post went with it."
NUMBER = "He wrote the number down, because a number that is not written down is only a feeling."

# Places on the screen
PASSAGE_1 = "200 300"
PASSAGE_2 = "200 400"
READ_IT_NOW = "240 668"
CLOSE = "240 750"


def path_hash(path):
    """std::hash<std::string> of a 32-bit C++ library, as the firmware uses it in file names."""
    data, factor, mask = path.encode(), 0x5BD1E995, 0xFFFFFFFF
    value = 0xC70F6907 ^ len(data)
    whole = len(data) & ~3
    for i in range(0, whole, 4):
        part = int.from_bytes(data[i : i + 4], "little") * factor & mask
        value = value * factor & mask ^ (part ^ part >> 24) * factor & mask
    if len(data) & 3:
        value = (value ^ int.from_bytes(data[whole:], "little")) * factor & mask
    value = (value ^ value >> 13) * factor & mask
    return value ^ value >> 15


def keep(card, path, passages):
    """Writes the store of passages of one book. passages: (text, chapter, offset in it, time)."""
    string = lambda text: struct.pack("<I", len(text.encode())) + text.encode()
    out = struct.pack("<BH", 4, len(passages)) + string("") + string("") + string(path)
    for text, chapter, offset, time in passages:
        out += struct.pack("<8HII", chapter, 0, 0, 1, 0, 0, 1, 0xFFFF, time, 0)
        out += struct.pack("<IIQ?", offset, offset + len(text), 0, True) + bytes(65 + 48)
        out += struct.pack("<H", len(text.encode())) + text.encode()
    store = card / ".crosspoint" / "clippings" / f"epub_{path_hash(path)}.bin"
    store.parent.mkdir(parents=True, exist_ok=True)
    store.write_bytes(out)


class FinishCase(ReaderCase):
    def shelf(self, passages=(), others=("How to Mend a Clock",), title="The Lamp at the End of the Pier"):
        """The book that is read first has two chapters of one page."""
        chapters = [f"<p>{SHADOW} {NUMBER}</p>", f"<p>{NUMBER} {SHADOW}</p>"]
        for i, name in enumerate((title, *others)):
            path = self.card / "Books" / f"{i}.epub"
            book(path, name, chapters, author="Ada Quill")
            os.utime(path, (1_780_900_000 - i * 86400,) * 2)
        if passages:
            keep(self.card, "/Books/0.epub", passages)

    def finish(self, more, start=READ_FIRST):
        """Reads the first book to its end, and goes on from there."""
        return self.run_script(start + "shot first\n" + NEXT + "shot last\n" + NEXT + "shot finis\n" + more)


class Finish(FinishCase):
    def test_one_refresh_and_the_piece_is_finished(self):
        self.shelf()
        run = self.finish("")
        self.assertEqual(len(run.between("last", "finis")), 1)
        self.assertIn(b"finished", run.file(".crosspoint/lamplight/states.json"))

    def test_a_second_tap_on_the_last_page_does_not_skip_it(self):
        self.shelf()
        run = self.run_script(READ_FIRST + NEXT + "tap 400 400\nwait 60\ntap 400 400\nidle\nwait 500\nshot twice\n")
        self.assertSameShot(run.shot("twice"), self.finish("").shot("finis"))

    def test_tap_on_a_passage_opens_its_page(self):
        self.shelf([(SHADOW, 0, 0, 1000), (NUMBER, 1, 0, 2000)])
        run = self.finish(f"tap {PASSAGE_2}\nidle\nwait 1000\nshot page\n")
        self.assertSameShot(run.shot("page"), run.shot("first"))

    def test_back_shows_the_last_page(self):
        self.shelf()
        run = self.finish("drag 100 400 400 400 120\nidle\nwait 1000\nshot back\n")
        self.assertSameShot(run.shot("back"), run.shot("last"))

    def test_read_it_now_and_close(self):
        self.shelf()
        run = self.finish(f"tap {READ_IT_NOW}\nidle\nwait 2000\nshot next\nhome_hold\nidle\nwait 1000\nshot home\n")
        self.assertIn(b"/Books/1.epub", run.file(".crosspoint/state.json"))
        self.assertTrue(run.shot("next") != run.shot("finis"))
        closed = self.finish(f"tap {CLOSE}\nidle\nwait 1000\nshot home\n")
        self.assertTrue(closed.shot("home") != closed.shot("finis"))

    def test_nothing_says_that_no_passage_was_kept(self):
        self.shelf()
        empty = self.finish("").shot("finis")
        # The rule above "You kept" is gone, the one above Next is not.
        self.assertEqual(set(empty[232][28:452]), {255})
        self.assertEqual(set(empty[484][28:452]), {0})
        self.shelf([(SHADOW, 0, 0, 1000)])
        self.assertEqual(set(self.finish("").shot("finis")[232][28:452]), {0})

    def test_nothing_to_read_next(self):
        self.shelf(others=())
        shot = self.finish("").shot("finis")
        self.assertEqual(set(shot[484][28:452]), {255})
        self.assertEqual({p for row in shot[634:702] for p in row}, {255})

    def test_remove_asks_once(self):
        self.shelf([(SHADOW, 0, 0, 1000), (NUMBER, 1, 0, 2000)])
        run = self.finish(
            f"hold {PASSAGE_2} 800\nidle\nwait 300\ntap 240 574\nidle\nwait 300\nshot asked\n"
            "tap 240 574\nidle\nwait 300\nshot kept\n"
            f"hold {PASSAGE_2} 800\nidle\nwait 300\ntap 240 574\nidle\nwait 300\ntap 240 510\nidle\nwait 500\nshot gone\n"
        )
        self.assertSameShot(run.shot("kept"), run.shot("finis"))
        stores = [f for f in (run.out / "card-changes/.crosspoint/clippings").iterdir() if f.suffix == ".bin"]
        saved = b"".join(f.read_bytes() for f in stores)
        self.assertIn(NUMBER.encode(), saved)
        self.assertNotIn(SHADOW.encode(), saved)
        self.assertTrue(run.shot("gone") != run.shot("finis"))

    def test_a_reader_that_lies_on_its_side(self):
        self.shelf([(SHADOW, 0, 0, 1000)])
        upright = self.finish("").shot("finis")
        self.settings(orientation=1)
        turn = "tap 240 150\nidle\nwait 500\n"
        run = self.run_script(READ_FIRST + "shot first\n" + turn + "shot last\n" + turn + "shot finis\n"
                              f"tap {PASSAGE_1}\nidle\nwait 1000\nshot page\n")
        self.assertSameShot(run.shot("finis"), upright)
        self.assertSameShot(run.shot("page"), run.shot("first"))


@unittest.skipUnless(zxingcpp, "needs zxing-cpp and pillow")
class PassageAsQr(FinishCase):
    def read(self, text, lines):
        """`lines` is how many the passage takes on the screen: the menu opens below them."""
        self.shelf([(text, 0, 0, 1000)])
        show = 304 + 34 * lines + 8
        run = self.finish(f"hold {PASSAGE_1} 800\nidle\nwait 300\ntap 240 {show}\nidle\nwait 500\nshot code\n")
        codes = zxingcpp.read_barcodes(Image.open(run.out / "code.png"))
        return [code.text for code in codes], run

    def test_the_text_and_one_line_that_says_where_it_is_from(self):
        text = "Pay for the shadows, not for the lamps. Größe: 3 °C."
        codes, _ = self.read(text, 2)
        self.assertEqual(codes, [text + "\n\nThe Lamp at the End of the Pier, Ada Quill"])

    def test_from_the_list_of_passages(self):
        self.shelf([(SHADOW, 0, 0, 1000), (NUMBER, 1, 0, 2000)])
        # The toolbar, More, Passages, then hold the second passage (its row runs from 276 to 430) for its box.
        ways = ("tap 240 400", "tap 383 752", "tap 120 522", "hold 240 330 800", "tap 240 462")
        steps = [f"{way}\nidle\nwait 800\nshot step{i}\n" for i, way in enumerate(ways)]
        run = self.run_script(READ_FIRST + "".join(steps) + "tap 240 300\nidle\nwait 500\nshot closed\n")
        codes = zxingcpp.read_barcodes(Image.open(run.out / "step4.png"))
        self.assertEqual([code.text for code in codes], [NUMBER + "\n\nThe Lamp at the End of the Pier, Ada Quill"])
        self.assertEqual(run.shot("closed")[122][240], 0)  # the rule under the heading of the list

    def test_every_length_up_to_the_limit_is_readable(self):
        source = len("\n\nThe Lamp at the End of the Pier, Ada Quill")
        for size, lines in ((78, 2), (79, 2), (271, 3), (272, 3), (858, 3)):
            with self.subTest(size=size):
                text = ("Lamps are lit at five. " * 40)[: size - source - 1] + "."
                codes, _ = self.read(text, lines)
                self.assertEqual([len(code) for code in codes], [size])

    def test_dark_on_white_at_night(self):
        self.settings(screenInverted=1)
        codes, run = self.read(SHADOW, 3)
        self.assertEqual(run.shot("code")[60][10], 0)  # the page is black
        self.assertEqual(run.shot("code")[120][10], 255)  # the field around the code is white
        self.assertEqual(len(codes), 1)

    def test_a_passage_that_is_too_long(self):
        codes, run = self.read("Lamps are lit at five. " * 40, 3)
        self.assertEqual(codes, [])
        self.assertTrue(run.shot("code") != run.shot("finis"))


class MovedBook(ReaderCase):
    def test_the_pictures_of_a_book_that_moved_to_the_read_folder(self):
        """The chapters that were laid out move along, and name the folder they were made in."""
        pictures = {f"p{i}.png": png(200, 200, lambda x, y: 0 if (x // i + y // 20) % 2 else 255) for i in (10, 20)}
        body = "<p>A lamp.</p><p><img src='p{}.png'/></p><p>And after it.</p>"
        book(self.card / "Books" / "A.epub", "A", [body.format(10), body.format(20)], pictures)
        self.settings(moveFinishedToReadFolder=1)
        run = self.run_script(
            READ_FIRST + "shot first\n" + NEXT + "shot second\n" + NEXT + "sleep\nwake\nidle\nwait 1000\n"
            "shot second_again\ntap 60 400\nidle\nwait 1000\nshot first_again\n"
        )
        self.assertTrue(run.shot("first") != run.shot("second"))
        self.assertSameShot(run.shot("second"), run.shot("second_again"))
        self.assertSameShot(run.shot("first"), run.shot("first_again"))


if __name__ == "__main__":
    unittest.main()
