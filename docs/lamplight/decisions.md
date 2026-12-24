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
| Coming from CrossPoint | Home key settings you changed stay; untouched ones get Lamplight's defaults, once | CrossPoint saves its defaults to the card, so they look like choices |
| Safe mode and recovery | Start with the light off | CrossPoint's saved light can be far brighter than Night |
| Drop cap lines | Set as part of the whole paragraph at the narrow width; the rest is then set again at full width | One breaker, no special case |
| Below 32 letters a line | Ragged right, at most two hyphens in a row | Justified text needs room to hide its spare space |
| Right-to-left, CJK, ruby and shaped scripts | Keep CrossPoint's own line breakers | They were written for those scripts |
| Page caches | Versions are CrossPoint's plus 100 | Neither firmware reads the other's pages from a shared card |
| What may be the author's text (`press`) | Stays in the EPUB with a note; only a class, never an id, marks a box | Sites make ids from headings, and a line too many is better than one that is gone |
| Everything taken out of an article (`press`) | A line in `press-report.json` | Nobody should have to find out by reading |
| Article without a date (`press`) | Not built | The last page has to show the date |
| Number of an article (`press`) | Given once, never changed, also when the issue grows | It is in the file's name, and the reader knows its place in a book by the name |
| Signs the fonts lack (`press`) | ✓ becomes √ and ✗ becomes ×; a table with others becomes text | In a picture both would be the same empty box, so yes would read as no |
| Folders inside a git repository (`press`) | Refused unless git ignores them | Article text must never be committed |
| Books over Wi-Fi (`press`) | A list on the reader of what was sent, as SHA-256 | The size alone misses a corrected number, and sending everything loses your place |
| Footnotes in lessons (`press`) | Refused; links go on a last page | A lesson is five short pages, and a note would need a sixth to jump to |
