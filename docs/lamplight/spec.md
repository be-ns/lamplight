# Lamplight design

Target: Xteink X4 Pro (ESP32-S3, 480x800 e-ink, 8 MB PSRAM). Base: CrossPoint `8be00a4d`, FreeInk SDK `564922d1`.
Numbers are pixels unless marked. px = pt x 150 / 72. Performance numbers are targets, not measurements.

## Principles, in order

1. Text first. At most one interface line on a reading page.
2. Nouns before verbs: Pieces, Passages, Sources, Next. No files or folders.
3. One touch for dark, no flash.
4. Progress without guilt: time left, never a score or an unread archive count.
5. One small surprise.
6. Readable first.

Not in scope: streaks, goals, percentages, statistics, ratings, notifications, typed notes, PDF, a browser, games.

## Rules for the code

- New code lives in `src/lamplight/` behind `LAMPLIGHT=1`. Each part has its own switch.
- Reuse CrossPoint's services before writing new ones. Text goes through `tr()`.
- Never remove or break the card installer (`SdFirmwareUpdateActivity`) or recovery mode. No Lamplight code runs before `setup()` has decided `recoveryFirmwareMode`.
- Safe mode: count restarts after a crash in NVS, reset after 60 s of normal use. At 3 in a row, start CrossPoint's own Home and reader, which stay in the build.
- Over-the-air checks answer "no update".
- No commercial fonts. All ornaments are original.
- Write data as temp file plus rename. A damaged file becomes `.bad` and defaults return.
- A save that the card does not take is reported to `lamplight::saves`. The reader then says so once, over the foot of the screen, and again only after a save that worked.

## Objects

**Piece** (book, article or lesson; id is its card path). States: shelf, new, reading, finished, dropped.
Added is new if it is in the newest issue or was sent by the reader, else shelf. New becomes shelf when a newer issue arrives or after 30 days. Reading starts at the first body page; finished is past the last page. A piece left on its last page is still being read, and one that finished stays finished when the reader wakes up on it. Drop leaves Continue and Next without a confirmation. Opening a dropped or finished piece from a list brings it back.

**Passage**: a kept highlight, with title, author and source. Keep, look up, go to, share as QR, remove (one confirmation). Uses `ClippingStore`.

**Issue**: a numbered, special or notes collection from a Source.

**Source**: a card folder. Defaults: `/Works in Progress` (Magazine), `/Books`, `/Lessons`. It shows a new count, or a neutral total when nothing is new. A magazine without its catalog has nothing new: its archive arrived in one day.

**Next**: up to 5 chosen, 3 shown. Fills with the next unread piece in the newest issue, one archive piece (changes on Monday or on Not now, and goes on to the following issue), and the newest unread book or lesson. Rows that stay empty get one article from each following back issue. Not now hides a piece for 7 days. Never empty while one unread piece exists.

**Time left**: words x (1 - part of the text before this page) / speed, starting at 230 words a minute. Without a word count, bytes / 1650 in place of words / speed. The opener and the sources of an article are not text. After 5 sessions of at least 3 minutes use the median, clamped to 120-500. When fewer than two pages follow "last page", under 90 minutes "N minutes left" (rounded up, as on the opener), else "N hours left" (to the nearest hour). Home and the foot of the page count with the same code, `src/lamplight/TextPlace.h`.

## Data

In `/.crosspoint/lamplight/`:

- `sources.json` `{version:1, sources:[{id,title,short_title,kind,folder}]}`
- `next.json` `{version, chosen[], snoozed[{path,until}]}`
- `states.json` `{version, items[{path,state,changed,topic,left}]}`: finished and dropped only, 2000 at most. `left` is the page a finished piece was closed on, when not at its end
- `light.json` `{version, light_on, day_step:14, warmth:60, night_floor_step:6, is_night, return_state}`

Catalog, in `<source>/.catalog/`:

- `index.json` `{version:2, issues:[{key,kind,label,numeral,year,lead,pieces}]}`
- `<key>.json` `{version:2, key, pieces:[{file,order,title,title_stack:[[word,pt]],standfirst,author,topic,words,published,added,shelf}]}`

Limits: 2000 pieces, 60 per file, 64 KB per file. No issues: key `all`. No catalog: CrossPoint's library index.

## Light

24 steps, 0 is off.

| Steps | PWM | Duty |
| --- | --- | --- |
| 1-8, warm only | 4882 Hz, 13 bit | 1 2 3 4 6 9 13 19 |
| 9-24, split by warmth | 25000 Hz, 10 bit | 3 4 6 9 14 20 30 45 66 98 145 215 318 470 695 1023 |

Never below 3000 Hz. A "Steady light" setting uses 9765 Hz, 12 bit for the night range.

States: off, day, night. Home tap from day or off goes to night: remember the state, fade to the floor, warm only, then night ink in one fast refresh. Home tap from night goes back. Changing light or warmth at night becomes day at the new value. It keeps Night's warm color so that nothing jumps; the chosen warmth changes only when the warmth itself was moved. With the light off, a warmth moved on the light sheet is kept for when the light comes on, and the edges of the page do nothing. Sleep keeps the state; wake restores it, never brighter, in the right ink first time.

Fade down 200 ms, up 600 ms, starting within 100 ms of the tap. No card writes during a fade; save once, 1 s after the last change. In code this is `LampNight`, because CrossPoint's "night mode" means inverted output.

**Lowest light** finds the night floor: step 1 stays lit until the reader taps Start, so that the eyes can get used to the dark. Then the light rises one step every 2 s until a tap on the page, and the screen says where it stopped. When the question comes over a page, the Home key goes back to that page.

## Type

- LamplightDay (Alegreya 430/700), LamplightNight (560/800 in day widths), LamplightDisplay (400). Also Literata and Atkinson Hyperlegible Next. Built by `tools/press/fonts.py`.
- Body 15 pt on a 34 px baseline step, 20 lines. Frame: top 38, sides 28, bottom 78. First baseline 62, last 708.
- Two-line titles are balanced and don't end line one on a small word.
- Smallest lowercase 12 px, capital labels 13 px, word gap 6 px. Gray never carries meaning.
- Drop cap: 3 lines, first paragraph of articles only. The lines beside it stay on its page.
- Pages: at least 2 lines of a paragraph at top and bottom; a heading keeps 2 lines after it.

**Line breaking** (Knuth-Plass, total fit): word space is the larger of the font's space and 0.215 em, never under 0.9 of that to the nearest pixel (7 and 6 px at 15 pt). r = (width - natural) / limit, limit 0.5 of the spaces when stretching and, when shrinking, the whole pixels that the gaps may give up. The gap after a word that is drawn narrower than the font says gives up none. The gaps of a line are even as drawn. Cost (1 + 100|r|^3 + penalty)^2, hyphen penalty 50, a second hyphen in a row adds 3000^2, never three. Hyphenate words of 6 letters or more, 2 before and 3 after. The last line is never half a word. Hanging right: `. ,` 0.55, `- ’` 0.5, `”` 0.45, `: ;` 0.35; hanging left: `“` 0.45, `‘` 0.5. Under 32 characters a line, set ragged right. Target: 300 words in 60 ms with 64 KB of PSRAM; over budget, right-to-left, ruby or CJK text uses CrossPoint's breaker.

**Letter fit**: shift each glyph by floor(((U.xMin + U.xMax) - (H.xMin + H.xMax)) / 128 + 0.5) px, from the unhinted (U) and hinted (H) 26.6 boxes.

**Night ink** swaps LamplightNight in under the same font id and skips the gray pass.

**White on black**, always or only at Night, lays the page out two sizes larger, without gray edges, and dithers pictures. The chosen size and the reading place stay.

## Look

Text runs x 28-452. Spaces 6, 12, 22, 34, 68. Rules: hair 1, strong 2, double 2+3 gap+1. No rounded corners, no shadows, words before icons. Touch targets at least 56, preferably 64. Three line ornaments: lamp, sprig, moon, one per screen, never on body pages.

Page turns use a fast refresh; a half refresh every 15 pages by day and 30 at night, on a new piece, and on the first Home after waking. A full refresh happens only on Clean the page.

## Screens

- **Home**: Continue [16,52,448,350] with title, standfirst, ornament or real cover, source and time left. Next [16,402,448,294], three rows of 84. Up to three Sources below, [y 696, h 88]. A piece that does not open says so once, and is not offered again until the next start or until it opens.
- **Issues**: newest issue in a cell [28,64,424,136], then a 5x5 grid from y 200, cells 84.8x100. Special, Notes and Topics below y 700.
- **Contents**: 5 rows of 120 from y 122; page rows, no scrolling. Tap opens, hold offers Read next and Drop. The word Sort is at [372,62,108,58].
- **Sort**: every piece of a source or an issue, 7 rows of 84 from y 148. Add, at the left, puts a piece on Home behind the others, and never takes one off: a sixth is refused. Then its place in Next stands there, white on black; a tap on it offers Move to top and Take off Home, after which the piece rests for 7 days, as after Not now. A box at the right says read, and takes it back. A folder goes newest first or unread first, and the tab On Home lists what was chosen, from every source, in its order.
- **Opener**: a typeset title page, built into article EPUBs by `press`.
- **Reader**: rule at y 748 whose read part is thicker and ends in a star with a few sparks behind it, with nodes at chapters (none over 12). Where a section with a node begins, and on the last page, the star has a tail. Below the rule is the time left, at baseline 780. Left third is back, right two thirds forward, center opens the toolbar, hold and drag keeps a passage. Left edge is light, right edge is warmth.
- **Light sheet**: swipe down anywhere; height 410. Night bar, light and warmth tracks, White on black, Clean the page.
- **Lowest light**: see Light.
- **Gray check**: once, at the first start by day. A line with gray edges, "Are the edges of these letters clean?", Yes and No. BOE panels start without gray edges.
- **Finish**: "Finis", what you kept, one suggestion from Next.
- **Sleep**: the real cover, or a typeset title in a double frame, white on a night sky, over a lamp with light around its flame. Above the title are six stars that belong to this piece, and the moon as it is that day. No progress, time or battery. The light goes off after the refresh.

Home is never more than one action away, and wake returns to the exact page. File transfer, USB drive, plugins, OPDS and the card installer move into Settings, "Card and connections". None of them disappears.

Voice: plain, sentence case, no exclamation marks.

## press

`press fonts | archive | sync | lesson <file.md> | check | load`

Turns a magazine archive and Markdown lessons into EPUBs with catalogs. The first source is Works in Progress.

- Read `robots.txt` at the start of each run and obey it. One request at a time, 2 s apart. Cache everything, so nothing is fetched twice. On 403, 429 or a request to stop, stop.
- Output is a personal reading copy: never published, shared or committed. The last page names the author, date and address.
- Don't copy the magazine's logo, illustrations or page designs into the firmware.
- Images fit 424x640 in gray. A redrawn chart is followed by the original, and is dropped if its values are off by more than 3% of the axis.
- An article is done when its word count is within 2% of the page.

Lessons go idea (90 words at most), example, question, then the answer on the next page, and what to keep.

## Tests

Unit tests for light, Next, time left, line breaking, catalogs, damaged data and safe mode. Screens compared to the design within 1 px. Every EPUB and five public-domain books, day and night: no lost words, no word gap under 6 px, no three hyphens in a row, the same line breaks both ways. Random input under sanitizers. 50 sleeps and wakes. The way back, tested on a device before and after installing.

A simulator proves nothing about light, flicker, ghosting, speed or memory. A test that didn't run is reported as "not run".

Targets: wake to text 2.0 s, Home 1.2 s, page turn 0.6 s, 60 KB of internal heap free, firmware under 6,200,000 bytes.
