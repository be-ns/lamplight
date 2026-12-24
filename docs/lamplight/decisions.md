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
| Safe mode and recovery | Start with the light off | CrossPoint's saved light can be far brighter than Night |
| Drop cap lines | Set as part of the whole paragraph at the narrow width; the rest is then set again at full width | One breaker, no special case |
| Below 32 letters a line | Ragged right, at most two hyphens in a row | Justified text needs room to hide its spare space |
| Right-to-left, CJK, ruby and shaped scripts | Keep CrossPoint's own line breakers | They were written for those scripts |
| Page caches | Versions are CrossPoint's plus 100 | Neither firmware reads the other's pages from a shared card |
| Changing between day and night ink | The light moves first; the page follows with one fast refresh once it has settled and no finger is on the glass | One change at a time, no flash |
| Day and night fonts | Same font ids, whole files kept in memory | A Night tap never lays the page out again and never waits for the card |
| Font files missing or broken | A cut is used only when all its styles load. Night then keeps the day cut, and a day cut that does not fit in memory is read from the card | A page in two weights looks like a mistake |
| Gray edges at Night | Off | A gray pass is a second flash in the dark |
| Baselines | Body text always starts on a whole line. Margins round to the nearest line, up when something is in the way | Pages match front to back, and small book margins do not open empty lines |
| Small headings and captions | Take a whole body line and share its baseline | The rhythm of the page stays |
| Night and Display fonts | Not offered in font lists | They are weights of one face, not choices |
| Fonts missing from the card | The choice is kept and Noto Sans stands in | Copying the fonts later just works |
| Korean | Keeps CrossPoint's line breaker | It splits words between syllables, without a hyphen |
| Web addresses | Break after a slash or before a mark, never with a hyphen | A hyphen would look like a part of the address |
| A line with no good break | Stays short instead of stretching past 1.3 em a gap | One torn line is worse than one short line |
| Centered lines | Balanced, and words stay whole | Titles and standfirsts |
| Fewer than 32 letters a line | Measured in the font in use | Wide faces get there at a smaller size |
| The book's indent and centered text | Win over the reader settings | The settings are for running text that doesn't say |
| Table cells | No first-line indent | It made short rows wrap |
| A picture and its caption | Move to the next page together | Unless the picture has the page to itself |
| Page height | Counted in baselines: the first at 62, the last at or above 708 | 20 lines at the default size, whatever room a face takes above and below |
| Paragraphs | An indent or space between them, never neither | Turning off CrossPoint's space must not run paragraphs together |
| Night on a page with a picture | One fast refresh, then the picture's grays | Without the second step the dark half of a photo turns solid black |
| A Night tap and the cleaning refresh | A tap never sets one off and never counts as a page | The flash would come exactly when you asked for dark |
| Tests on the simulator | `test/lampsim`, run with the real firmware and compared by pixels and refreshes | Unit tests did not see any of the faults found there |
| What may be the author's text (`press`) | Stays in the EPUB with a note; only a class, never an id, marks a box | Sites make ids from headings, and a line too many is better than one that is gone |
| Everything taken out of an article (`press`) | A line in `press-report.json` | Nobody should have to find out by reading |
| Article without a date (`press`) | Not built | The last page has to show the date |
| Number of an article (`press`) | Given once, never changed, also when the issue grows | It is in the file's name, and the reader knows its place in a book by the name |
| Signs the fonts lack (`press`) | ✓ becomes √ and ✗ becomes ×; a table with others becomes text | In a picture both would be the same empty box, so yes would read as no |
| Folders inside a git repository (`press`) | Refused unless git ignores them | Article text must never be committed |
| Books over Wi-Fi (`press`) | A list on the reader of what was sent, as SHA-256 | The size alone misses a corrected number, and sending everything loses your place |
| Footnotes in lessons (`press`) | Refused; links go on a last page | A lesson is five short pages, and a note would need a sixth to jump to |
