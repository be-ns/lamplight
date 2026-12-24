"""T6: the text of a book, whole and in order, and how its lines are set. prove.py does it for any EPUB."""

import copy
import os
import pathlib
import tempfile
import unittest

import invented
import prove
from lampsim import SENTENCES, book, known, prose

NOTES = """<p>The keeper kept a book<a epub:type="noteref" href="#n1">1</a> of the hours, and nobody
asked for it<a epub:type="noteref" href="#n2">2</a> in his time.</p>
<aside epub:type="footnote" id="n1"><p>It is in the museum now.</p></aside>
<aside epub:type="footnote" id="n2"><p>Two people did, in the end, and neither came back.</p></aside>"""


def words(text, baseline=62):
    return [{"x": 28, "baseline": baseline, "font": 1, "style": 0, "text": word} for word in text.split()]


@unittest.skipUnless(os.environ.get("LAMPSIM") and os.environ.get("LAMPFONTS"), "Set LAMPSIM and LAMPFONTS")
class BookCase(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = pathlib.Path(folder.name)
        self.path = self.folder / "book.epub"


class Checker(BookCase):
    """The checker finds what it is there for."""

    def pages(self):
        """The words of each page of a short book, and the blocks of its file."""
        invented.write(self.path, chapters=1, seed=5)
        simulator = prove.Simulator(self.path, self.folder / "read")
        blocks, _ = prove.read_book(self.path)
        found = []
        for drawn, _ in simulator.pages(False, 40):
            if len(drawn) < 8:
                break
            found.append(drawn)
        return blocks, found

    @staticmethod
    def rules(blocks, pages):
        proof = prove.Proof(blocks)
        for number, drawn in enumerate(pages, 1):
            if not proof.page(number, drawn):
                break
        if not proof.done():
            proof.problem(0, "text", "the end is missing")
        return [problem["rule"] for problem in proof.problems]

    def test_it_sees_lost_repeated_and_swapped_words(self):
        blocks, pages = self.pages()
        self.assertGreater(len(pages), 5)
        self.assertEqual(self.rules(blocks, pages), [])

        def damaged(change):
            other = copy.deepcopy(pages)
            change(other)
            self.assertIn("text", self.rules(blocks, other))

        def lose_a_word(pages):
            del pages[2][20]

        def repeat_a_word(pages):
            pages[2].insert(20, dict(pages[2][20]))

        def swap_two_words(pages):
            page = pages[3]
            i = next(i for i in range(9, len(page)) if page[i]["text"][:1] != page[i + 1]["text"][:1])
            page[i], page[i + 1] = page[i + 1], page[i]

        def change_a_letter(pages):
            word = next(word for word in pages[3][15:] if word["text"].isalpha() and len(word["text"]) > 3)
            word["text"] = "q" + word["text"][1:]

        def lose_a_line(pages):
            last = pages[1][30]["baseline"]
            pages[1] = [word for word in pages[1] if word["baseline"] != last]

        def lose_a_page(pages):
            del pages[4]

        def repeat_a_page(pages):
            pages.insert(4, pages[4])

        def lose_the_end(pages):
            del pages[-1]

        for change in (
            lose_a_word,
            repeat_a_word,
            swap_two_words,
            change_a_letter,
            lose_a_line,
            lose_a_page,
            repeat_a_page,
            lose_the_end,
        ):
            with self.subTest(change=change.__name__):
                damaged(change)

    def test_lines(self):
        """Three hyphens in a row, half a word on the last line, a lone line, a heading at the bottom."""
        block = prove.Block("p")
        block.add("one overlooked complicated river understanding")
        lines = ["one over-", "looked com-", "plicated river un-", "derstanding"]
        proof = prove.Proof([block])
        proof.page(1, [word for i, line in enumerate(lines[:3]) for word in words(line, 640 + 34 * i)])
        proof.page(2, words(lines[3]))
        proof.check_lines()
        rules = [p["rule"] for p in proof.problems if p["rule"] != "gap-small"]  # every word is at x 28 here
        self.assertEqual(rules, ["hyphens", "end-of-word", "lone-line"])

        heading, text = prove.Block("h2"), prove.Block("p")
        heading.add("The lamp")
        text.add("Nobody asked.")
        proof = prove.Proof([heading, text])
        proof.page(1, words("The lamp", 708))
        proof.page(2, words("Nobody asked."))
        proof.check_lines()
        self.assertIn("heading", [p["rule"] for p in proof.problems])

    def test_notes_at_the_foot_of_the_page(self):
        """In the order of the file, or below their marks with † and ‡."""
        blocks = prove.blocks_of(
            f'<html xmlns:epub="http://www.idpf.org/2007/ops"><body>{NOTES}</body></html>'.encode()
        )
        self.assertEqual([block.note for block in blocks], [False, True, True])
        plain = "The keeper kept a book 1 of the hours, and nobody asked for it 2 in his time. "
        first, second = "It is in the museum now. ", "Two people did, in the end, and neither came back."
        self.assertEqual(self.rules(blocks, [words(plain + first + second)]), [])
        marked = plain.replace("1", "†").replace("2", "‡")
        self.assertEqual(self.rules(blocks, [words(marked + "† " + first + "‡ " + second)]), [])
        self.assertEqual(self.rules(blocks, [words(marked + "† " + first + "‡ Two people"), words(second[11:])]), [])
        self.assertIn("text", self.rules(blocks, [words(marked + "† " + first)]))

    def test_a_note_at_the_foot_may_come_after_later_text(self):
        """A note is drawn below its mark, after the text that follows the mark on the same page."""
        blocks = prove.blocks_of(
            f'<html xmlns:epub="http://www.idpf.org/2007/ops"><body>{NOTES}<h2>THE END</h2>'
            "<p>Nobody asked.</p></body></html>".encode()
        )
        body = "The keeper kept a book † of the hours, and nobody asked for it ‡ in his time. THE END Nobody asked."
        first, second = "† It is in the museum now.", "‡ Two people did, in the end, and neither came back."
        self.assertEqual(self.rules(blocks, [words(f"{body} {first} {second}")]), [])
        self.assertIn("text", self.rules(blocks, [words(f"{body} {first}")]))
        # the notes read below a page whose mark is on another page are not accepted
        body_one = "The keeper kept a book † of the hours, and nobody asked for it ‡ in his time."
        self.assertIn("text", self.rules(blocks, [words(body_one), words(f"THE END Nobody asked. {first} {second}")]))


class Books(BookCase):
    """Rules of T6 on invented books."""

    def prove(self, *chapters, **more):
        book(self.path, "Invented", chapters, css=invented.CSS, **more)
        return prove.prove(self.path)

    def assertRules(self, result, *rules):
        broken = [problem for problem in result["problems"] if problem["rule"] in (rules or prove.RULES)]
        self.assertEqual(broken, [])

    def test_a_long_hard_text(self):
        invented.write(self.path, chapters=6, seed=1)
        result = prove.prove(self.path)
        self.assertGreater(result["pages"], 80)
        self.assertRules(result, "text", "letters", "margin", "hyphens", "end-of-word", "heading", "night")

    def test_lists_tables_notes_and_descriptions(self):
        table = "<table><tr><th>Lamp</th><th>Oil</th></tr>" + "<tr><td>The one on the stairs</td><td>12</td></tr>" * 3
        listed = "<ol><li>The keeper</li><li>The clerk</li></ol><ul><li>The river</li></ul>"
        picture = '<p><img src="none.png" alt="A lamp"/></p>'
        result = self.prove(
            prose(1) + listed + table + "</table>" + picture + prose(1) + NOTES + "<h2>THE END</h2>" + prose(2)
        )
        self.assertRules(result, "text", "letters", "margin", "night")
        self.assertEqual(result["descriptions"], 1)

    def test_a_word_joiner_is_not_drawn(self):
        self.assertRules(
            self.prove("<p>The keeper\u2060—who had two lamps\u2060—trimmed the wick at dusk.</p>"), "letters"
        )

    @known("Q06")
    def test_even_lines(self):
        invented.write(self.path, chapters=4, seed=2)
        self.assertRules(prove.prove(self.path), "gap-large")

    @known("Q07")
    def test_no_narrow_gap(self):
        invented.write(self.path, chapters=20, seed=2)
        self.assertRules(prove.prove(self.path, day_only=True), "gap-small")

    @known("Q08")
    def test_no_hyphen_is_added_to_an_address_or_a_number(self):
        address = (
            "https://example.org/stable/4141653?data=eyJlbWFpbCI6InNvbWVvbmVAZXhhbXBsZS5vcmciLCJpZCI6NDcxMX0&amp;seq=1"
        )
        blocks = prove.blocks_of(f"<html><body><p>{address}</p></body></html>".encode())
        book(self.path, "Invented", [f"<p>{address}</p>"], css=invented.CSS)
        for drawn, _ in prove.Simulator(self.path, self.folder / "read").pages(False, 1):
            text = "".join(word["text"] for word in drawn if word["baseline"] < prove.FOLIO)
        self.assertEqual(text, "".join(blocks[0].letters))

    @known("Q09")
    def test_no_lone_line_after_a_page_with_a_drop_cap(self):
        """A paragraph with a drop cap that is one line longer than the page below its heading."""
        words = " ".join([SENTENCES[0]] * 10).split()
        for count in (99, 105, 111, 117):
            chapter = f'<h2>One</h2><p class="first">{" ".join(words[:count])}</p>'
            with self.subTest(words=count):
                self.assertRules(self.prove(chapter + prose(1)), "lone-line")

    def test_a_short_paragraph_with_a_drop_cap_at_every_height_of_the_page(self):
        """Four and five lines, of which three stand beside the letter, below text and below a heading."""
        words = " ".join([SENTENCES[0]] * 10).split()
        for count in (18, 23):
            for above in range(13, 19):
                before = "<p>" + "<br/>".join(["The keeper trimmed the wick."] * above) + "</p>"
                for heading in ("", "<h2>Two</h2>"):
                    chapter = f'{before}{heading}<p class="first">{" ".join(words[:count])}</p>'
                    with self.subTest(words=count, above=above, heading=bool(heading)):
                        self.assertRules(self.prove(chapter + prose(1)), "text", "lone-line", "heading", "night")

    def test_a_first_paragraph_of_three_pages_ends_with_two_lines(self):
        words = " ".join(SENTENCES * 8).split()
        for count in range(214, 238, 3):
            chapter = f'<h2>One</h2><p class="first">{" ".join(words[:count])}</p>'
            with self.subTest(words=count):
                result = self.prove(chapter + prose(1))
                self.assertGreaterEqual(result["pages"], 3)
                self.assertRules(result, "text", "lone-line", "heading", "night")

    @known("Q10")
    def test_a_long_heading_takes_the_text_below_it_along(self):
        """Five lines of heading, and a paragraph of three lines with room for two."""
        heading = f"<h2>{SENTENCES[0]} {SENTENCES[0][:30]}</h2>"
        after = f"<p>{SENTENCES[0]}</p>"
        for lines in range(5, 12):
            before = "<p>" + "<br/>".join(["The keeper trimmed the wick."] * lines) + "</p>"
            with self.subTest(lines=lines):
                self.assertRules(self.prove(before + heading + after + prose(2)), "heading")

    @known("Q11")
    def test_a_row_of_dashes_ends_at_the_margin(self):
        self.assertRules(self.prove("<p>+" + "-" * 70 + "+ and more</p>"), "margin")
