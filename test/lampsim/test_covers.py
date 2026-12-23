"""The cover of a book on Home: made while Home is in use, kept on the card."""

import unittest
import zipfile

from lampsim import ReaderCase, book, png

HOME = "idle\nshot first\nwait 3000\nshot home\n"
COVER = slice(180, 300)  # 120 px wide, in the middle
ROWS = slice(154, 334)  # below a title of one line


def add_cover(path, picture):
    with zipfile.ZipFile(path) as epub:
        files = {name: epub.read(name) for name in epub.namelist()}
    item = b'<manifest><item id="cover" href="cover.png" media-type="image/png" properties="cover-image"/>'
    files["o/p.opf"] = files["o/p.opf"].replace(b"<manifest>", item)
    files["o/cover.png"] = picture
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as epub:
        for name, data in files.items():
            epub.writestr(name, data)


def disc(x, y):
    return 0 if (x - 200) ** 2 + (y - 200) ** 2 < 100**2 else 255


class HomeCover(ReaderCase):
    def shelf(self, cover=None, title="Salt"):
        path = self.card / "Books" / "A.epub"
        book(path, title, ["<p>" + "A low sun moved over the yard. " * 80 + "</p>"], author="Ada Quill")
        if cover:
            add_cover(path, cover)

    def picture(self, shot):
        return [row[COVER] for row in shot[ROWS]]

    def thumb(self, run):
        (path,) = (run.out / "card-changes/.crosspoint").glob("epub_*/thumb_180.bmp")
        return path.read_bytes()

    def test_the_cover_comes_after_home_and_stays_on_the_card(self):
        self.shelf()
        bare = self.run_script(HOME).shot("home")
        self.shelf(png(400, 600, disc))
        run = self.run_script(HOME)
        # The first drawing did not wait for it.
        self.assertEqual([e["mode"] for e in run.events if e["type"] == "refresh"][-2:], ["half", "fast"])
        cover = self.picture(run.shot("home"))
        self.assertEqual((cover[60][60], cover[60][5], cover[150][60]), (0, 255, 255))
        self.assertGreater(len(self.thumb(run)), 120 * 180 // 8)
        self.assertSameShot(run.shot("home")[345:], bare[345:])
        # From then on it is there at once.
        again = self.run_script("idle\nwait 500\ntap 240 150\nidle\nwait 2000\nshot book\nhome_hold\nidle\nshot again\n")
        self.assertEqual(len(again.between("book", "again")), 1)
        self.assertEqual(self.picture(again.shot("again")), cover)

    def test_a_book_opens_while_its_cover_is_being_made(self):
        self.shelf()
        page = self.run_script("idle\nwait 500\ntap 240 150\nidle\nwait 2000\nshot page\n").shot("page")
        self.shelf(png(600, 900, disc))
        run = self.run_script("wait 5000\ntap 240 150\nidle\nwait 2000\nshot page\n")
        self.assertSameShot(run.shot("page")[:745], page[:745])

    def test_at_night_the_picture_is_not_a_negative(self):
        self.shelf(png(400, 600, disc))
        day = self.run_script(HOME).shot("home")
        self.settings(screenInverted=1)
        night = self.run_script(HOME).shot("home")
        self.assertEqual(self.picture(night), self.picture(day))
        self.assertEqual((night[10][10], day[10][10]), (0, 255))

    def test_no_cover_and_a_damaged_one_leave_home_as_it_is(self):
        self.shelf()
        bare = self.run_script(HOME)
        self.assertEqual(self.thumb(bare), b"")
        self.shelf(b"not a picture")
        self.assertSameShot(self.run_script(HOME).shot("home"), bare.shot("home"))

    def test_the_two_lines_of_a_title_do_not_touch(self):
        for title in ("The Lamp at the End of the Pier", "Happy Gypsy Quay hid behind the hills"):
            with self.subTest(title=title):
                self.shelf(png(400, 600, disc), title=title)
                shot = self.run_script(HOME).shot("home")
                # Every pixel of ink that hangs together with the first line, whose letters stand in row 110.
                todo = [(x, 110) for x in range(40, 440) if shot[110][x] == 0]
                seen = set(todo)
                while todo:
                    x, y = todo.pop()
                    for spot in ((x + i, y + j) for i in (-1, 0, 1) for j in (-1, 0, 1)):
                        if spot not in seen and shot[spot[1]][spot[0]] == 0:
                            seen.add(spot)
                            todo.append(spot)
                self.assertTrue(seen)
                self.assertLess(max(y for _, y in seen), 135)

    def test_a_long_title_goes_before_the_cover(self):
        title = "Why We Stopped Building Beautiful Railway Stations and What It Would Take to Begin Again"
        self.shelf(title=title)
        bare = self.run_script(HOME).shot("home")
        self.shelf(png(400, 600, disc), title=title)
        self.assertSameShot(self.run_script(HOME).shot("home"), bare)


if __name__ == "__main__":
    unittest.main()
