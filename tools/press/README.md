# press

Turns the magazine Works in Progress and Markdown lessons into small EPUBs and catalogs for Lamplight.

What it makes is a personal reading copy. Don't publish it, share it or commit it. Git ignores `card/`, `.cache/` and every EPUB.

## Set up

Python 3.11 or newer, on macOS or Linux. From the repository's root:

```sh
python3 -m venv .venv
. .venv/bin/activate
pip install -r tools/press/requirements.txt
cd tools
```

All commands run from `tools/`.

## Commands

| Command | What it does |
| --- | --- |
| `python3 -m press fonts` | Builds the fonts into `card/.fonts`. Do this first |
| `python3 -m press archive` | Builds the whole magazine, newest issue first. Run it again to go on after a stop |
| `python3 -m press sync` | Looks for new articles and builds only those |
| `python3 -m press lesson FILE.md` | Builds a lesson. The same title replaces the earlier one |
| `python3 -m press check` | Checks the whole card folder |
| `python3 -m press load --usb PATH` | Copies the card folder to the reader's card, mounted at PATH |
| `python3 -m press load --wifi --host crosspoint.local` | Sends books and catalogs to the reader's file transfer screen |

`--card` picks another card folder, `--cache` another place for saved pages. Neither can be inside a git repository that doesn't ignore it, so that no article can be committed. Only one press at a time can work in a folder.

`load` checks first and refuses a card with problems. With `--usb` it also refuses a folder that holds files but no `.crosspoint` or `.fonts` folder, because that is probably not the reader's card. If it is, add `--any-folder`.

The first load has to go over USB: the reader doesn't let anyone make a `.catalog` folder over Wi-Fi. Fonts also only go over USB. Nothing on the reader is ever deleted.

Over Wi-Fi only books that changed are sent, because the reader forgets the place in a book that is replaced. To know which ones, `load` keeps a list of what it sent in `.catalog/sent.json` on the reader. A book of the right size that isn't on the list is read back once and compared.

## How it treats the site

In each run it reads `robots.txt` before it asks for anything else, and obeys it. When everything is saved already, it asks for nothing at all. It asks for one thing at a time, 2 seconds apart, as `lamplight-press (personal reading copy)`, and saves every page and picture so that nothing is asked for twice. Only `sync` asks again for lists that can grow and for articles that weren't there.

If the site refuses (403, 429 and a few like them) the run stops at once. A picture host that refused is left alone from then on; delete its line in `.cache/press/refused.json` to ask again. One whose `robots.txt` can't be read is left alone until the next run.

## What the report says

`card/press-report.json` lists every article as built, or says why it wasn't. An article is only built when its text has as many words as the page, give or take 2%, and when the page gives a date for the last page.

- `left_out` has a line for everything that was removed: why, how it starts and how long it is
- `notes` has a line for everything that was changed, couldn't be used, or was kept although it may not belong to the text
- `lists_with_problems` has the pages with lists of articles that couldn't be read, or not to their end

What press isn't sure about stays in the text. So read the notes of a few articles after the first run. Which words in a class mean a box around the text is written at the top of `magazine.py`, with everything else that depends on how the site's pages look.

A picture that failed for a reason that may pass is tried again on the next run. If the report is lost, press reads from the EPUBs which number each article has.

## The first page

`opener.py` sets the title, the line under it and the authors for the reader's page of 424 x 689 pixels, and knows where each line lands on the glass. It fits at the reader's default text size and margins; with larger type the page runs over. A long title gets smaller, then the rule and the lamp make room. `check` adds up the page again from the EPUB and reports one that is too tall.

## Headings, first letters and addresses

A short line in bold between two paragraphs becomes a heading, unless the article also has long ones, such as the questions of an interview. The report notes each. The first paragraph gets a large first letter, but not if it is short or starts with a number.

A link's address stands on the last pages. `press` ends its lines after a slash or before a dot, a hyphen and the like, because the reader would add hyphens that aren't in the address. With larger type than the default it still does.

## Pictures

Pictures become 8-bit gray JPEGs of at most 424 x 640 pixels. A photograph more than 1.6 times as wide as high goes on its side, on its own page. A drawing (much of it is one light shade) loses its empty margins, gets white paper and darker lines, and goes on its side from 1.2 times, because its letters are only 6 pixels high on the width of the page. A Datawrapper chart in a frame is replaced by the picture that Datawrapper keeps of it, or by a title and a QR code if there is none. Videos are always a title and a QR code.

A table of up to three columns stays a table. A wider one becomes a picture on its side, with letters small enough for one page if they can still be read.

## Redrawing a chart

A chart that is hard to read in four grays can be drawn again by hand. Article pictures are numbered in the order of the page, so the third picture of `/issue/some-article/` is `some-article-3`. Put three files in `.cache/press/redraws/`:

- `some-article-3.png`: the drawing, a 1-bit PNG, 424 pixels wide and at most 640 high
- `some-article-3.json`: the values it was drawn from, `{"axis": [0, 100], "values": {"2010": 14.2}}`
- `some-article-3.second.json`: a second reading of the original, made without looking at the first

If any value differs by more than 3% of the axis, the drawing isn't used and the report says so. Otherwise it is shown before the original. Run `archive` again to rebuild the article.

## Writing a lesson

See `examples/why-ice-floats.md`. A lesson has a title, one line under it if you like, and five sections in this order: Idea (90 words at most), Example, Question, Answer, What to keep. Each starts a new page. Pictures are files beside the Markdown file.

Links are plain words in the text, and their addresses go on a last page, Sources. There are no footnotes. Code between lines of three backticks keeps its lines.

## Tests

```sh
python3 -m unittest discover -s tools/test -p "test_press*.py"
```

Run this from the repository's root. The tests use an invented magazine on a local server and never the real site.
