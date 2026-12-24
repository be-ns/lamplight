# press

Turns the magazine Works in Progress and Markdown lessons into small EPUBs and catalogs for Lamplight.

What it makes is a personal reading copy. Don't publish it, share it or commit it. Git ignores `card/`, `.cache/` and every EPUB.

## Set up

Python 3.11 or newer. From the repository's root:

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

`--card` picks another card folder, `--cache` another place for saved pages. `load` checks first and refuses a card with problems.

The first load has to go over USB: the reader doesn't let anyone make a `.catalog` folder over Wi-Fi. Fonts also only go over USB. Nothing on the reader is ever deleted.

## How it treats the site

It reads `robots.txt` at the start of each run and obeys it. It asks for one thing at a time, 2 seconds apart, as `lamplight-press (personal reading copy)`, and saves every page and picture so that nothing is asked for twice. If the site refuses (403, 429 and a few like them) the run stops at once. A picture host that refused is left alone from then on; delete its line in `.cache/press/refused.json` to ask again.

`card/press-report.json` lists every article as built, or says why it wasn't. An article is only built when its text has as many words as the page, give or take 2%. `left_out` counts the words of each box that was removed, and `notes` lists pictures that couldn't be used. A picture that failed for a reason that may pass is tried again on the next run.

Everything that depends on how the site's pages look is in `magazine.py`.

## Redrawing a chart

A chart that is hard to read in four grays can be drawn again by hand. Article pictures are numbered in the order of the page, so the third picture of `/issue/some-article/` is `some-article-3`. Put three files in `.cache/press/redraws/`:

- `some-article-3.png`: the drawing, a 1-bit PNG, 424 pixels wide and at most 640 high
- `some-article-3.json`: the values it was drawn from, `{"axis": [0, 100], "values": {"2010": 14.2}}`
- `some-article-3.second.json`: a second reading of the original, made without looking at the first

If any value differs by more than 3% of the axis, the drawing isn't used and the report says so. Otherwise it is shown before the original. Run `archive` again to rebuild the article.

## Writing a lesson

See `examples/why-ice-floats.md`. A lesson has a title, one line under it if you like, and five sections in this order: Idea (90 words at most), Example, Question, Answer, What to keep. Each starts a new page. Pictures are files beside the Markdown file.

## Tests

```sh
python3 -m unittest discover -s tools/test -p "test_press*.py"
```

They use an invented magazine on a local server and never the real site.
