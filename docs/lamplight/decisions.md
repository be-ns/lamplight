# Decisions

| Choice | Default | Why |
| --- | --- | --- |
| Home key | Tap is Night while reading, hold is Home | Dark is the thing you want fastest |
| Body text | 15 pt, justified, hyphenated | About 34 characters a line at 424 px, measured in Alegreya |
| Body face | Alegreya, as LamplightDay and LamplightNight | Free, sturdy on e-ink, real italics |
| Night face | Heavier, but with the day face's widths | Lines break in the same places day and night |
| Repository | Fork of CrossPoint with its history | Credit stays intact and upstream still merges |
| Light changed by hand at Night | Becomes day at exactly the light you see, warmth included | No jump in color under your finger |
| Leaving safe mode | A minute of normal use clears the count; the next restart tries Lamplight again | No setting to find when something is broken |
| Coming from CrossPoint | Settings you changed stay; untouched ones get Lamplight's defaults, once. The Home key's three presses count as one setting | CrossPoint saves its defaults to the card, so they look like choices |
| Safe mode and recovery | Light off; no font on the card is read, and the font choice is kept | A bad font file must not break the way back, and CrossPoint's saved light can be far brighter than Night |
| Drop cap lines | Set as part of the whole paragraph at the narrow width; the rest is then set again at full width | One breaker, no special case |
| Below 32 letters a line | Ragged right, at most two hyphens in a row | Justified text needs room to hide its spare space |
| Right-to-left, CJK, ruby and shaped scripts | Keep CrossPoint's own line breakers | They were written for those scripts |
| Squeezed word gaps | Whole pixels, down to 0.9 of the space to the nearest pixel: 7 to 6 px at 15 pt, nothing at 12 and 13 pt, where the space is 5 px | A gap is drawn in whole pixels. At 12 pt a tenth of the space, shared out, drew gaps of 3 and 4 px |
| A word drawn narrower than the font says | The gap after it is not squeezed. It is widened by a pixel where it would still round to less than the tightest gap, counted from where the word truly ends | Letters step in whole pixels, so a word can be drawn a pixel short. Counted that way, such a gap came to 5 px at 15 pt (Q07) |
| Gaps of a justified line | Even between the words as they are drawn, not as the font measures them | What the letters of a word gain or lose stays inside the word. The white between two words is what the eye sees |
| English hyphens | Two letters before and three after, as the patterns are made. CrossPoint's page keeps three and three | A line of 34 letters needs every break. With the two rows above, lines with a gap over 18 px fell from 34 to 27 percent |
| Paragraphs that keep CrossPoint's line breaker | It adds no third hyphen in a row either. A word alone on its line is still split | With breaks after two letters it found more places for a hyphen, and one real page had three lines in a row ending with one |
| Room between letters to hide a loose line | Not used | Tried. Letters move in whole pixels, and one pixel is 7 percent of a letter: a spaced line shows beside its neighbours. The proof also counts room inside a word as part of the gap after it, so it does not see the gain (Q06) |
| Page caches | Lamplight's own version numbers, above 180, raised with every change of layout, here or upstream | Neither firmware reads the other's pages from a shared card |
| Changing between day and night ink | The light moves first; the page follows with one fast refresh once it has settled and no finger is on the glass | One change at a time, no flash |
| Day and night fonts | Same font ids, whole files kept in memory | A Night tap never lays the page out again and never waits for the card |
| Font files missing or broken | A cut is used only when all its styles load. Night then keeps the day cut, and a day cut that does not fit in memory is read from the card | A page in two weights looks like a mistake |
| Gray edges at Night | Off | A gray pass is a second flash in the dark |
| Baselines | Body text always starts on a whole line. Margins round to the nearest line, up when something is in the way | Pages match front to back, and small book margins do not open empty lines |
| Small headings and captions | Take a whole body line and share its baseline | The rhythm of the page stays |
| Night and Display fonts | Not offered in font lists | They are weights of one face, not choices |
| Fonts missing from the card | The choice is kept and Noto Sans stands in | Copying the fonts later just works |
| Books folder | Read from the folder itself, not from CrossPoint's library index | Books copied by a computer do not mark that index as old |
| Books count as new | For 30 days after the date of the file | A folder has no newest issue |
| Reading starts | On the second page | The first page is an opener or a cover |
| Topic of the week | Counted from finished articles, kept in `states.json` | The catalog files need no search |
| Archive article in Next | The choice of the week is kept in `next.json`; last week's comes back only when nothing else is left | It changes on Monday and not on each visit |
| No clock | "Not now" counts from the day the clock is set; nothing grows old | A reader without a clock still works |
| Everything put off | "Not now" is ignored | Next is never empty while something is unread |
| Reading pace | Kept in `pace.json`, the last 15 sittings | The session log holds no word counts |
| Length of an unopened book | From the packed size of its chapters | Close enough to choose by; exact after the first opening |
| Korean | Keeps CrossPoint's line breaker | It splits words between syllables, without a hyphen |
| Web addresses | Break after a slash or before a mark, never with a hyphen | A hyphen would look like a part of the address |
| A line with no good break | Stays short instead of stretching past 1.3 em a gap | One torn line is worse than one short line |
| Centered lines | Balanced, and words stay whole | Titles and standfirsts |
| Fewer than 32 letters a line | Measured in the font in use | Wide faces get there at a smaller size |
| The book's indent and centered text | Win over the reader settings | The settings are for running text that doesn't say |
| Table cells | No first-line indent | It made short rows wrap |
| A picture and its caption | Move to the next page together | Unless the picture has the page to itself |
| A paragraph with a drop cap at the end of a page | The lines below the letter break like any others. The lines beside it only move with it: when the last line would stand alone and no line below the letter can go along, the letter, its lines and the heading above them open the next page, and this page ends early | A short page is better than one line alone, and a letter without its lines is worse than both |
| The heading can't go along with its drop cap paragraph (more than 6 lines in all, or nothing else on the page) | Everything stays, and the last line stands alone | A heading at the foot of a page without its text is worse |
| Page height | Counted in baselines: the first at 62, the last at or above 708 | 20 lines at the default size, whatever room a face takes above and below |
| Opener lower block | 47 px higher than the first spec: facts rule 657, facts text 691, closing rule 709, lamp centred near 495 | The page's last baseline is at most 708 (see Page height), so the spec's 738 and 756 cannot be kept |
| Paragraphs | An indent or space between them, never neither | Turning off CrossPoint's space must not run paragraphs together |
| Night on a page with a picture | One fast refresh, then the picture's grays | Without the second step the dark half of a photo turns solid black |
| A Night tap and the cleaning refresh | A tap never sets one off and never counts as a page | The flash would come exactly when you asked for dark |
| Tests on the simulator | `test/lampsim`, run with the real firmware and compared by pixels and refreshes | Unit tests did not see any of the faults found there |
| What may be the author's text (`press`) | Stays in the EPUB with a note; only a class, never an id, marks a box | Sites make ids from headings, and a line too many is better than one that is gone |
| Everything taken out of an article (`press`) | A line in `press-report.json` | Nobody should have to find out by reading |
| Article without a date (`press`) | Not built | The last page has to show the date |
| Number of an article (`press`) | Given once, never changed, also when the issue grows | It is in the file's name, and the reader knows its place in a book by the name |
| Characters without a shape | Word joiners, zero-width spaces and joiners, direction marks, the unseen signs of mathematics, variation selectors and tags draw nothing and take no room, in every font. They still steer lines | A font has no glyph for most of them, and a box in every "word—" is worse than any one missing letter |
| A sign the font lacks | Written with characters the font has, from a short sorted table (`LampStandIn.cpp`): a hyphen for U+2011, °C for ℃, ¹⁄₅ for ⅕, ff for a ligature. Only when the font lacks it, and only on the glass: the text of the book, clippings and search stay as they are | The page says what the file says. A font that has the sign draws its own |
| Fractions the font lacks | Small figures and a fraction slash when the font has them, else plain digits, with a thin space after a whole number | 2⅕ must not read as 21/5 |
| A letter with a mark the font lacks | The letter, and the mark too when the font has it as a combining mark that sits above or below the middle. One mark above and one below at most; horns, hooks and strokes are left out | A right letter with a mark missing reads; a box does not |
| What no font has | Chinese, Japanese, emoji and other symbols stay the font's box for unknown characters | A gap would hide that something is missing, and a wrong letter would lie. No font file is added for them |
| A second font for missing letters | None for reading fonts. The built-in Noto Sans would add a few rare Latin letters and signs and nothing for Chinese or emoji, in another face, and linking it makes every letter of a page ask two fonts | CrossPoint's chain stays for book fonts and for the font of the menus |
| Signs the fonts lack (`press`) | ✓ becomes √ and ✗ becomes ×; a table with others becomes text | In a picture both would be the same empty box, so yes would read as no |
| Folders inside a git repository (`press`) | Refused unless git ignores them | Article text must never be committed |
| Books over Wi-Fi (`press`) | A list on the reader of what was sent, as SHA-256 | The size alone misses a corrected number, and sending everything loses your place |
| Footnotes in lessons (`press`) | Refused; links go on a last page | A lesson is five short pages, and a note would need a sixth to jump to |
| Names of the sources on Home | As `sources.json` on the card has them, English by default | They are the reader's data, like folder names |
| Long Lamplight blocks inside CrossPoint's files | Left there for now | Moving them risks pages that were tested as they are; better with the next upstream merge |
| Text against the right edge | Ends where its ink ends, read from the boxes of its glyphs. Labels in capitals also start with their ink at a left edge; other text starts at the place of its first letter | An italic f reaches 6 px past its own width. The lines of a list begin at one x, whatever their first letter |
| Warmth moved while the light is off | Kept for later and saved; the light stays off | The sheet shows the control at all times, so a touch must count |
| Edge slides while the light is off | Do nothing, as in CrossPoint | Nothing on the page would show the change |
| A save that the card does not take | One note over the foot of the screen for 5 s, at the first save that fails. Again only after a save that worked, or after a restart. No touch waits for it, and turning the page ends it | The place and the Passages must not get lost without a word, and reading must go on |
| Full card or another fault | One wording for both: "Could not save to the card. It may be full." | A short write looks the same either way, and counting the free room reads the whole table of the card |
| A save that keeps failing | Tried again with the next page or the next change, never in between | With room on the card it works again without a restart, and each failed try costs a read of the card's whole table |
| A message over the page | Its 2.5 s start when it is on the glass | A full card answers after a second or more, and "This passage was not kept" was over before anyone saw it |
| Date of a file that the reader writes | The clock's, in local time. Without a set clock, 1 January of the year of the build, as before | A folder of articles sent over Wi-Fi is sorted by it, and it tells which are new |
| Night on the cover | Drawn from numbers made of the title, so a piece keeps its stars. A new moon is not there, and neither is the moon of a clock that was not set | Each piece looks like itself, and the sky is true |
| Side of the moon | As seen from the northern half of the world | The reader doesn't know where it is |
| Unread, for a piece that was read to its end | Its place is forgotten, also on its last page, and it starts at its first page. Passages and bookmarks stay. One that was marked as read in the middle keeps its place | Its old place says only that it was finished |
| Star taken off in Sort | The same as Not now | Home would offer the piece again at once |
