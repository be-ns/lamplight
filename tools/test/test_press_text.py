"""Nothing the author wrote may go missing or change: text, notes, links, tables and pictures."""

import io
import struct
import unittest
import zipfile
from unittest import mock

import lxml.html
from PIL import Image

import press_fixture as fixture
from press_cases import BRIDGE, Folder, Press
from press import body, check, epub, fetch, files, magazine, pictures, words
from press.record import Record


def text(paragraphs: int, seed: int = 1) -> str:
    return fixture.simple(seed, paragraphs * 70)


def before_the_bio(markup: str):
    """Puts something after the text box, where no text would be expected."""
    return lambda page: page.replace(b'<section class="author-bio">', markup.encode() + b'<section class="author-bio">')


class Whole(Press):
    """What looks like a box but may be the author's stays in the text."""

    def test_ids_are_no_sign_of_a_box(self):
        self.only(text(4) + '<h2 id="h-the-social-cost-of-housing">The social cost of housing</h2>' + text(4, 2)
                  + '<h2 id="h-the-bio-lab">The bio lab that changed the world</h2>' + text(4, 3)
                  + '<section id="sharing-the-land"><h2>Sharing the land</h2><p>All of it stays.</p></section>'
                  + text(3, 4))
        for heading in ("The social cost of housing", "The bio lab that changed the world", "Sharing the land"):
            self.assertIn(f"{heading}</h2>", self.text())
        self.assertIn("All of it stays.", self.text())

    def test_short_lines_in_bold_are_headings(self):
        entry = self.only(text(4) + "<p><strong>Pilot plants</strong></p>" + text(4, 2)
                          + "<p><b>Who</b><b> pays?</b></p>" + text(3, 3))
        self.assertIn("Pilot plants</h2>", self.text())
        self.assertIn("Who pays?</h2>", self.text())
        self.assertIn("a line in bold is set as a heading: Pilot plants", entry["notes"])

    def test_other_lines_in_bold_stay_as_they_are(self):
        for markup in ("<h2>A temple</h2><p><b>London</b></p>" + text(1, 5),
                       text(1, 5) + "<p><b>London</b></p><p><b>Built in 1992</b></p>" + text(1, 6),
                       text(1, 5) + "<p><b>Do not breathe it in.</b></p>" + text(1, 6),
                       text(1, 5) + "<p><b>Who pays?</b></p>" + text(1, 6) + f"<p><b>{'What of the others ' * 5}?</b></p>"
                       + text(1, 7)):
            entry = self.only(text(4) + markup + text(4, 2))
            self.assertIn("<strong>", self.text())
            self.assertEqual([note for note in entry["notes"] if "bold" in note], [])

    def test_a_description_with_signs_written_twice(self):
        self.only(text(8) + '<img src="/uploads/pier.jpg" alt="Rope &amp;amp; tar.&amp;nbsp;">')
        self.assertIn('alt="Rope &amp; tar."', self.text())

    def test_notes_and_references_after_the_text_box(self):
        links = "".join(f'<li><a href="https://l.example/{i}">Smith {1900 + i}, The ledger</a></li>' for i in range(8))
        entry = self.only(text(20).replace("</p>", '<sup><a href="#fn1">1</a></sup></p>', 1), change=before_the_bio(
            '<ol class="footnotes"><li id="fn1">Ledger of 1871, folio nine.</li></ol>'
            f'<section class="references"><h2>References</h2><ol>{links}</ol></section>'))
        self.assertIn('<a href="#n1">1</a>', self.text())
        self.assertIn('<li id="n1">Ledger of 1871, folio nine.</li>', self.text().replace("\n", ""))
        self.assertEqual(self.text().count("The ledger</li>") + self.text().count("The ledger\n</li>"), 8)
        self.assertIn("kept, beside the main text: Ledger of 1871, folio nine.", entry["notes"])

    def test_the_check_reads_the_whole_address_on_the_last_page(self):
        self.only(text(8))
        path, parts = self.card / self.report()[BRIDGE]["file"], self.book()
        last = parts["end.xhtml"].decode()
        address = f"{magazine.SITE}/issue/{BRIDGE}/"
        self.assertIn(address, last.replace("<br/>", ""))
        self.assertIn("bridge", last.rpartition("/issue/")[2])
        head, _, tail = last.rpartition("bridge")
        parts["end.xhtml"] = f"{head}ferry{tail}".encode()
        with zipfile.ZipFile(path, "w") as book:
            for name, data in parts.items():
                book.writestr(name, data)
        self.assertTrue(any("doesn't name the author, date and address" in line for line in check.check(self.card)))

    def test_a_picture_above_the_text_box(self):
        self.only(text(12), change=lambda page: page.replace(
            b'<div class="content">', b'<figure class="hero"><img src="/uploads/pier.jpg"><figcaption>The north pier.'
                                      b'</figcaption></figure><div class="content">'))
        self.assertIn("images/01.jpg", self.book())
        self.assertIn("The north pier.", self.text())

    def test_a_picture_that_stands_with_the_standfirst(self):
        line = f'<p class="standfirst">{fixture.BRIDGE[3]}</p>'.encode()
        self.only(text(12), change=lambda page: page.replace(
            line, b'<div class="hero">' + line + b'<img src="/uploads/pier.jpg"></div>'))
        self.assertIn("images/01.jpg", self.book())
        self.assertIn(fixture.BRIDGE[3], self.text("opener"))
        self.assertNotIn(fixture.BRIDGE[3], self.text())

    def test_an_interview_may_end_with_the_author(self):
        turns = "".join(f"<p><strong>{name}:</strong> Turn {i} of the talk.</p>"
                        for i, name in enumerate(["Mia Forge", "Ada Quill"] * 4))
        self.only(text(8) + turns, bio="")
        found = self.text()
        self.assertEqual([found.count(f"Turn {i} of the talk") for i in range(8)], [1] * 8)
        self.assertLess(found.index("Turn 6"), found.index("Turn 7"))
        self.assertNotIn("About the author", self.text("end"))

    def test_the_list_may_show_the_start_of_the_text(self):
        first = " ".join(f"word{i}" for i in range(80))
        self.only(f"<p>{first}</p>" + text(10), standfirst=" ".join(first.split()[:55]) + "…",
                  change=lambda page: page.replace(b'<p class="standfirst">', b'<p class="gone">', 1).replace(
                      " ".join(first.split()[:55]).encode() + "…</p>".encode(), b"</p>", 1))
        self.assertIn("word1 word2", self.text())
        self.assertIn("word79", self.text())

    def test_every_removal_is_in_the_report(self):
        entry = self.only(text(12) + "<aside class='promo'>Buy the tote bag</aside>")
        self.assertIn("adverts: Buy the tote bag (4 words)", entry["left_out"])
        self.assertTrue(any(line.startswith("newsletter: Get our newsletter") for line in entry["left_out"]))

    def test_a_drawing_leaves_a_note_and_its_caption(self):
        entry = self.only(text(6) + "<figure><svg><rect/><text>1871 lime prices</text></svg>"
                          "<figcaption>Lime.</figcaption></figure>" + text(6, 2))
        self.assertIn("a drawing that press can't read: 1871 lime prices (3 words, 1 picture, player or table)",
                      entry["left_out"])
        self.assertTrue(any("picture" in note for note in entry["notes"]))
        self.assertIn("Lime.", self.text())

    def test_text_for_screen_readers_is_left_out(self):
        entry = self.only(text(6) + '<p>See <a href="https://l.example/">the ledger<span class="screen-reader-text">'
                          " (opens in a new tab)</span></a> today.</p>" + text(6, 2))
        self.assertIn("See the ledger today.", self.text())
        self.assertIn("only read aloud: (opens in a new tab) (5 words)", entry["left_out"])

    def test_text_the_page_hides_stays_with_a_note(self):
        entry = self.only(text(6) + '<p style="display: none">The rest of the story.</p>' + text(6, 2))
        self.assertIn("The rest of the story.", self.text())
        self.assertIn("kept, though the page hides it: The rest of the story.", entry["notes"])

    def test_a_very_deep_page_is_read_to_its_end(self):
        entry = self.only(text(6) + "<div>" * 300 + "Deep words" + "</div>" * 300 + "<p>Words after them.</p>")
        self.assertEqual(entry["status"], "built")
        self.assertIn("Deep words", self.text())
        self.assertIn("Words after them.", self.text())

    def test_signs_that_no_file_can_hold(self):
        self.only(text(6) + "<p>One\uffff two&#xFFFE; three&#x0B; four&#1; five.</p>" + text(6, 2))
        self.assertIn("One two three four five.", self.text())

    def test_a_page_without_a_title(self):
        entry = self.only(text(12), change=lambda page: page.replace(b"<h1>The price of a bridge</h1>", b"").replace(
            b"<title>The price of a bridge - Works in Progress</title>", b""))
        self.assertEqual((entry["status"], entry["title"]), ("built", "The price of a bridge"))

    def test_a_title_that_is_nowhere_comes_from_the_address(self):
        page = fetch.Page(magazine.SITE + "/issue/a-bridge/", b"<main><h1><img src='t.png'></h1>"
                          b"<time>5 March 2026</time><p>Words.</p></main>", "text/html")
        found = magazine.article(page, magazine.Listed(page.url, "", ["Ada Quill"], "", ""))
        self.assertEqual(found.title, "A bridge")
        self.assertIn("the page has no title, so this one comes from its address", found.record.notes)


class Dates(Press):
    """The last page of an article has to show its date."""

    @staticmethod
    def without_machine_dates(page: bytes) -> bytes:
        head, _, rest = page.partition(b'<script type="application/ld+json">')
        return (head + rest.partition(b"</script>")[2]).replace(b'<time datetime="2026-03-05">', b"<time>")

    def test_an_impossible_date_is_not_used(self):
        entry = self.only(text(12), day="0000-00-00")
        self.assertEqual((entry["status"], entry["piece"]["published"]), ("built", "2026-03-05"))

    def test_the_date_that_readers_see_is_enough(self):
        self.only(text(12), change=self.without_machine_dates)
        self.assertIn("Published 5 March 2026", self.text("end"))

    def test_an_article_without_any_date_is_not_built(self):
        entry = self.only(text(12), change=lambda page: self.without_machine_dates(page).replace(
            b"5th March 2026", b""))
        self.assertEqual(entry["status"], "not built")
        self.assertIn("gives no date", entry["reason"])


class Notes(Press):
    """A link to a note always leads to it."""

    def leads(self, markup: str) -> str:
        """`only` checks that every link has its target, and that no id is there twice."""
        entry = self.only(text(3) + markup)
        self.assertEqual(entry["status"], "built", entry["reason"])
        return self.text()

    def test_two_notes_in_one_paragraph(self):
        found = self.leads('<p>Stone.<sup><a href="#fn1">1</a></sup> Lime.<sup><a href="#fn2">2</a></sup></p>'
                           + text(6, 2) + '<p><span id="fn1">1</span> One.<br><span id="fn2">2</span> Two.</p>')
        self.assertEqual(found.count('<a href="#n1">'), 2)

    def test_a_note_in_a_table(self):
        found = self.leads('<p>Stone.<sup><a href="#fn1">1</a></sup></p>' + text(6, 2)
                           + '<table><tr id="fn1"><td>1</td><td>Ledger one.</td></tr></table>')
        self.assertIn('<a href="#n1">1</a>', found)

    def test_a_link_to_the_last_figure(self):
        self.leads('<p>See <a href="#f1">Fig 1</a>.</p>' + text(6, 2)
                   + '<figure id="f1"><img src="/uploads/pier.jpg"></figure>')

    def test_a_link_to_nothing_is_only_text(self):
        self.assertIn("<p>See above.</p>", self.leads('<p>See <a href="#gone">above</a>.</p>' + text(6, 2)))

    def test_a_block_inside_a_link(self):
        self.leads('<a href="#fn1"><div>1</div></a>' + text(6, 2) + '<p id="fn1">Note.</p>')

    def test_the_same_id_twice(self):
        found = self.leads('<p>Stone<a href="#fn1">1</a></p>' + text(6, 2)
                           + '<div id="fn1"><p id="fn1">Note.</p></div><p id="fn1">Again</p>')
        self.assertEqual(found.count('id="n1"'), 1)

    def test_notes_marked_with_a_name(self):
        found = self.leads('<p>Stone.<sup><a href="#fn1">1</a></sup></p>' + text(6, 2)
                           + '<p><a name="fn1"></a>1. The ledger.</p>')
        self.assertIn('<p id="n1">1. The ledger.</p>', found)

    def test_a_malformed_link_is_only_text(self):
        entry = self.only(text(6) + '<p>See <a href="http://[insert link]">the ledger</a>.</p>' + text(6, 2))
        self.assertEqual(entry["status"], "built")
        self.assertIn("<p>See the ledger.</p>", self.text())
        self.assertIn("a link that is not to a web page is only text: http://[insert link]", entry["notes"])


class Shown:
    """Pictures that only write down what they were asked for."""
    notes: list = []
    seen = 0

    def picture(self, address, alt, caption):
        return f'<img src="{address}"/>{pictures.captioned(caption)}'

    def table(self, rows, header, caption):
        return f"<p>{rows}</p>"

    def code(self, title, address):
        return f"<p>{title} {address}</p>"

    def missing(self, reason, alt, caption):
        return f"<p>{reason}</p>"


class Markup(unittest.TestCase):
    def markup(self, html: str) -> str:
        made = body.Body(lxml.html.fromstring(f"<div>{html}</div>"), "https://site.example/a/", Shown(), Record())
        lxml.html.fromstring(f"<div>{made.markup}</div>")
        return made.markup.replace("\n", "")

    def test_raised_figures_in_tables_and_captions(self):
        found = self.markup("<table><tr><th>Year</th><th>Cost</th></tr>"
                            "<tr><td>1871</td><td>14,000<sup>2</sup></td></tr></table>"
                            '<figure><img src="p.jpg"><figcaption>Stock of 10<sup>9</sup> barrels.</figcaption>'
                            "</figure>")
        self.assertIn("<td>14,000<sup>2</sup></td>", found)
        self.assertIn("Stock of 10<sup>9</sup> barrels.", found)

    def test_raised_figures_in_a_picture_of_a_table(self):
        found = self.markup("<table><tr><th>A<th>B<th>C<th>D</tr><tr><td>14,000<sup>2</sup><td>CO<sub>2</sub>"
                            "<td>19<sup>th</sup> year<td>5<sup>a</sup></tr></table>")
        for cell in ("14,000²", "CO₂", "19th year", "5^a"):
            self.assertIn(cell, found)

    def test_text_between_list_items(self):
        self.assertEqual(self.markup("<ul>First the lime.<li>One</li></ul>"),
                         "<ul><li>First the lime.</li><li>One</li></ul>")

    def test_a_list_that_goes_on_at_three(self):
        counted = ('<ol class="counted"><li><span class="made">3. </span>third</li>'
                   '<li><span class="made">4. </span>next</li></ol>')
        self.assertEqual(self.markup('<ol start="3"><li>third</li><li>next</li></ol>'), counted)
        self.assertEqual(self.markup("<ol><li>first</li></ol>"), "<ol><li>first</li></ol>")

    def test_a_player_that_loads_late(self):
        found = self.markup('<iframe src="about:blank" data-src="https://www.youtube.com/embed/abc"></iframe>')
        self.assertIn("https://youtu.be/abc", found)

    def test_picture_versions_without_spaces(self):
        found = self.markup('<img src="s.jpg" srcset="s.jpg 300w,l.jpg 1400w">')
        self.assertIn("https://site.example/a/l.jpg", found)

    def test_a_short_row_beside_a_merged_cell(self):
        table = lxml.html.fromstring("<table><tr><td>a<td>b<td rowspan=2>c</tr><tr><td>d</tr>"
                                     "<tr><td>e<td>f<td>g</tr></table>")
        self.assertEqual(body.grid(table)[0], [["a", "b", "c"], ["d", "", ""], ["e", "f", "g"]])

    def test_no_word_is_lost_in_a_mixed_page(self):
        html = ("<p>One <em>two</em></p>three<ul><li>four<p>five</p><table><tr><td>six<td>seven</table></li></ul>"
                "<dl><dt>eight<dd>nine</dl><details><summary>ten</summary>eleven</details><pre>twelve\n thirteen</pre>"
                "<h5>fourteen</h5><custom-part>fifteen</custom-part><blockquote>sixteen<ol><li>seventeen</ol></blockquote>")
        found = words.plain(lxml.html.fromstring(f"<div>{self.markup(html)}</div>"))
        self.assertEqual(found, words.plain(lxml.html.fromstring(f"<div>{html}</div>")))


def with_odd_exif() -> bytes:
    """A sound JPEG that says "turn me" and gives its unit of resolution as text."""
    tags = struct.pack("<HHI4s", 0x112, 3, 1, struct.pack("<HH", 6, 0)) + struct.pack("<HHI4s", 0x128, 2, 4, b"dpi\0")
    exif = b"Exif\0\0II*\0" + struct.pack("<I", 8) + struct.pack("<H", 2) + tags + struct.pack("<I", 0)
    data = fixture.picture(600, 400)
    return data[:2] + b"\xff\xe1" + struct.pack(">H", len(exif) + 2) + exif + data[2:]


class Pictures(Folder):
    def test_a_picture_with_odd_facts_about_itself(self):
        image = Image.open(io.BytesIO(pictures.fit(with_odd_exif())[0]))
        self.assertEqual(image.size, (424, 600))

    def test_whatever_is_wrong_with_a_picture_is_only_noted(self):
        for error in (struct.error("odd"), RuntimeError("odd"), AttributeError("odd"), MemoryError("odd")):
            shown = pictures.Pictures(lambda address: b"data", "x", self.card / ".fonts", self.folder)
            with mock.patch.object(pictures, "fit", side_effect=error):
                self.assertIn("Its caption.", shown.picture("https://x.example/p.jpg", "", "Its caption."))
            self.assertEqual(len(shown.notes), 1)

    def test_sixteen_bits_of_gray(self):
        chart = Image.new("I;16", (600, 400), 65535)
        chart.paste(20000, (100, 100, 300, 390))
        out = io.BytesIO()
        chart.save(out, "PNG")
        dark, light = Image.open(io.BytesIO(pictures.fit(out.getvalue())[0])).getextrema()
        self.assertLess(dark, 100)
        self.assertGreater(light, 250)

    def table(self, cell: str) -> tuple[bytes, list[str]]:
        shown = pictures.Pictures(None, "x", self.card / ".fonts", self.folder)
        table = f"<div><table><tr><th>A<th>B<th>C<th>D</tr><tr><td>1<td>{cell}<td>3<td>4</tr></table></div>"
        made = body.Body(lxml.html.fromstring(table), "https://site.example/a/", shown, Record())
        return shown.files.get("images/01.png", made.markup.encode()), made.record.notes + shown.notes

    def test_yes_and_no_in_a_wide_table(self):
        yes, notes = self.table("✓")
        self.assertNotEqual(yes, self.table("✗")[0])
        self.assertEqual(yes, self.table("√")[0])
        self.assertEqual(notes, ["✓ is set as √, because the reader's fonts don't have it"])
        self.assertEqual("CO₃⁻² ɑ ḵ 2⅙".translate(words.SIGNS), "CO₃¯² α k 2¹⁄₆")

    def test_a_sign_that_the_font_lacks(self):
        data, notes = self.table("★")
        self.assertIn("★", data.decode())  # The table is text, and the reader has other fonts for it.
        self.assertIn("★", notes[0])

    def test_a_code_never_leaves_the_page(self):
        address = "https://maps.example/embed?pb=" + "a1B" * 466
        image = Image.open(io.BytesIO(pictures.qr(address)))
        left, _, right, _ = image.convert("L").point(lambda value: 255 - value).getbbox()
        self.assertGreater(left, 0)
        self.assertLess(right, image.width)

    def test_an_address_too_long_for_a_code(self):
        shown = pictures.Pictures(None, "x", self.card / ".fonts", self.folder)
        self.assertIn("A map", shown.code("A map", "https://maps.example/?pb=" + "a1B" * 1000))
        self.assertEqual((shown.files, len(shown.notes)), ({}, 1))


class FullDisk(Press):
    def test_it_is_not_the_fault_of_the_picture(self):
        """The run stops, and the next one gets the picture."""
        write = files.write

        def full(path, data):
            if data.startswith(b"\xff\xd8"):
                raise OSError(28, "No space left on device")
            write(path, data)

        markup = text(6) + '<p><img src="/uploads/pier.jpg"></p>' + text(6, 2)
        with mock.patch.object(files, "write", full), self.assertRaises(OSError):
            self.only(markup)
        self.assertEqual(self.only(markup)["notes"], [])
        self.assertIn("images/01.jpg", self.book())

    def test_nothing_half_written_stays(self):
        with mock.patch.object(files.os, "fsync", side_effect=OSError(28, "No space left on device")):
            self.assertRaises(OSError, files.write, self.folder / "a.json", b"{}")
        self.assertEqual([path.name for path in self.folder.iterdir()], ["card"])


class SameBytes(Folder):
    def test_the_same_book_has_the_same_bytes(self):
        """Otherwise the reader gets it again, and forgets the place in it."""
        font = self.card / ".fonts" / "LamplightDisplay" / "LamplightDisplay-Regular.ttf"
        with mock.patch("fontTools.ttLib.tables._h_e_a_d.timestampNow", side_effect=[1, 2]):
            self.assertEqual(epub.cut_font(font, "The price"), epub.cut_font(font, "The price"))


if __name__ == "__main__":
    unittest.main()
