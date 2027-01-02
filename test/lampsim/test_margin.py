"""The small drawing at the foot of one page of a piece."""

import unittest

from lampsim import NEXT_PAGE, ReaderCase, book

LINE = "She read on by the light of the lamp, which grew warmer as the house went quiet. "
PAGES = 13
LAST_PAGE = "drag 120 400 400 400 150\nidle\nwait 500\n"
OPEN = "idle\nwait 500\ntap 240 150\nidle\nwait 3000\n"
PLACE = (428, 452, 722, 746)  # left, right, top, bottom


def pages(turn=NEXT_PAGE):
    return OPEN + turn.join(f"shot p{i}\ntext p{i}\n" for i in range(PAGES))


class Margin(ReaderCase):
    def setUp(self):
        super().setUp()
        self.piece("The Lamp at the End of the Pier")

    def piece(self, title, length=100):
        book(self.card / "Books" / "A.epub", title, [f"<p>{LINE * 9}</p>" * (length // 9)], author="Ada Quill")

    def drawn(self, script=None, **settings):
        """The pages with a drawing, and the box of its ink: what is other than with the switch off."""
        script = script or pages()
        self.settings(marginDrawings=0, **settings)
        run = self.run_script(script)
        plain = [run.shot(f"p{i}") for i in range(PAGES)]
        self.settings(**settings)
        run = self.run_script(script)
        found = {}
        for i in range(PAGES):
            ink = [
                (x, y)
                for y, (one, two) in enumerate(zip(plain[i], run.shot(f"p{i}")))
                if one != two
                for x, (a, b) in enumerate(zip(one, two))
                if a != b
            ]
            if ink:
                xs, ys = zip(*ink)
                found[i] = (min(xs), max(xs) + 1, min(ys), max(ys) + 1)
        return found, run

    def margin(self, shot):
        return [row[PLACE[0] : PLACE[1]] for row in shot[PLACE[2] : PLACE[3]]]

    def assertInPlace(self, box, place=PLACE):
        left, right, top, bottom = box
        self.assertTrue(place[0] <= left < right <= place[1] and place[2] <= top < bottom <= place[3], box)

    def test_one_page_has_a_drawing_and_it_is_always_the_same(self):
        found, run = self.drawn()
        ((page, box),) = found.items()
        self.assertInPlace(box)
        self.assertGreater(page, 0)
        # The first time the pages are laid out, the second time they are read from the card.
        margin = self.margin(run.shot(f"p{page}"))
        # Turned back to, and read from the card after a sleep.
        again = self.run_script(
            OPEN + NEXT_PAGE * (page + 1) + f"shot after\n{LAST_PAGE}shot back\nsleep\nwake\nidle\nshot woken\n"
        )
        self.assertEqual(self.margin(again.shot("back")), margin)
        self.assertEqual(self.margin(again.shot("woken")), margin)
        self.assertEqual({gray for row in self.margin(again.shot("after")) for gray in row}, {255})

    def test_at_night(self):
        # White on black has larger letters, so the same place in the text can be a few pages later.
        ((page, box),) = self.drawn(screenInverted=1)[0].items()
        self.assertInPlace(box)
        self.assertGreater(page, 0)

    def test_every_text_size(self):
        self.piece("The Lamp at the End of the Pier", length=36)
        for size in (12, 14, 16, 18):
            with self.subTest(size=size):
                ((_, box),) = self.drawn(fontSize=size)[0].items()
                self.assertInPlace(box)

    def test_it_makes_way_for_the_star_at_the_end(self):
        """In a short piece it can be on the last page, where the star stands at the right."""
        self.piece("Salt", length=18)
        found, run = self.drawn()
        ((page, box),) = found.items()
        self.assertIn("last page", run.said(f"p{page}"))
        self.assertIn("FINIS", run.said(f"p{page + 1}").upper())
        self.assertInPlace(box, (28, 52, 722, 746))

    def test_the_title_chooses_the_drawing(self):
        first = self.drawn()
        self.piece("How to Mend a Clock")
        self.assertNotEqual(self.drawn()[0], first[0])


if __name__ == "__main__":
    unittest.main()
