"""The page and the light change between day and Night together, without a flash."""

import unittest

from lampsim import NEXT_PAGE, OPEN_FIRST_BOOK, ReaderCase, book, png

PROSE = "<p>" + "She read on by the light of the lamp, which grew warmer as the house went quiet. " * 12 + "</p>"
FAST = {"fast", "turn"}


def black(rows):
    return sum(row.count(0) for row in rows)


class Ink(ReaderCase):
    def setUp(self):
        super().setUp()
        book(self.card / "Books" / "A.epub", "A", [PROSE * 30])

    def day_and_night(self, script, **settings):
        self.settings(**settings)
        return self.run_script(OPEN_FIRST_BOOK + NEXT_PAGE + script)

    def test_a_tap_changes_the_page_with_one_fast_refresh(self):
        run = self.day_and_night("shot day\nhome\nidle\nwait 2000\nshot night\nhome\nidle\nwait 2000\nshot again\n")
        self.assertGreater(black(run.shot("night")), black(run.shot("day")) * 1.02)
        self.assertSameShot(run.shot("day"), run.shot("again"))
        self.assertEqual(len(run.between("day", "night")), 1)
        self.assertLessEqual({e["mode"] for e in run.between("day", "night")}, FAST)

    def test_the_page_ends_in_the_ink_of_the_light(self):
        for gap in (5, 100, 200, 300, 500, 700):
            with self.subTest(gap=gap):
                run = self.day_and_night(
                    "home\nwait 20\ndrag 400 400 120 400 80\n"
                    f"wait {gap}\nhome\nidle\nwait 3000\nshot quick\n"
                    "drag 120 400 400 400 150\nidle\nwait 500\n" + NEXT_PAGE + "wait 2000\nshot calm\n"
                )
                self.assertAlmostEqual(black(run.shot("quick")) / black(run.shot("calm")), 1, delta=0.005)

    def test_light_changed_by_hand_ends_night_on_the_page_too(self):
        run = self.day_and_night(
            "shot day\nhome\nidle\nwait 2000\nshot night\ndrag 8 600 8 350 600\nidle\nwait 2000\nshot after\n"
        )
        self.assertGreater(black(run.shot("night")), black(run.shot("day")) * 1.02)
        self.assertAlmostEqual(black(run.shot("after")) / black(run.shot("day")), 1, delta=0.005)

    def test_a_page_turned_during_the_fade_is_drawn_once(self):
        run = self.day_and_night("shot a\nhome\nwait 20\ndrag 400 400 120 400 80\nidle\nwait 3000\nshot b\n")
        self.assertEqual([e for e in run.between("a", "b") if e["changed"] == 0], [])

    def test_never_cleaning_is_never(self):
        for name, start in (("day", ""), ("night", "idle\nhome\nidle\nwait 2000\n")):
            with self.subTest(book_opened_by=name):
                self.settings(refreshFrequency=5)
                run = self.run_script(start + OPEN_FIRST_BOOK + "shot a\n" + NEXT_PAGE * 8 + "shot b\n")
                modes = [e["mode"] for e in run.between("a", "b")]
                self.assertGreaterEqual(len(modes), 8)
                self.assertNotIn("half", modes)

    def test_a_picture_stays_through_the_change(self):
        book(
            self.card / "Books" / "A.epub",
            "A",
            [PROSE + "<div><img src='ramp.png'/></div>" + PROSE * 6],
            {"ramp.png": png(400, 260, lambda x, y: x * 255 // 399)},
        )
        run = self.run_script(
            OPEN_FIRST_BOOK + NEXT_PAGE + "shot day\nhome\nidle\nwait 2000\nshot night\nhome\nidle\nwait 2000\nshot again\n"
        )
        # Text has gray edges by day only, so count in the rows of the picture.
        grays = lambda rows: sum(n for n in (row.count(89) + row.count(204) for row in rows) if n > 120)
        self.assertGreater(grays(run.shot("day")), 20_000, "the picture is on this page")
        for name in ("night", "again"):
            self.assertAlmostEqual(grays(run.shot(name)) / grays(run.shot("day")), 1, delta=0.01)
        for first, last in (("day", "night"), ("night", "again")):
            modes = [e["mode"] for e in run.between(first, last)]
            self.assertEqual(len(modes), 2, modes)
            self.assertIn(modes[0], FAST)
            self.assertEqual(modes[1], "gray_overlay")


if __name__ == "__main__":
    unittest.main()
