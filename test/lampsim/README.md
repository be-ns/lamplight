# Tests on the simulated reader

These run the real firmware in `lampsim` (see `tools/simulator`) with scripts of touches, then check the pixels on the glass, the refreshes, the light and the files on the card. Linux only.

```sh
pip install -r tools/press/requirements.txt
python3 tools/press/fonts.py card/.fonts
export LAMPSIM=$PWD/build/lampsim/lampsim LAMPFONTS=$PWD/card
python3 -m unittest discover -s test/lampsim               # everything, about three minutes
cd test/lampsim && python3 -m unittest test_t05_actions    # one suite
```

Without the two variables every test is skipped. GitHub runs all of them for each pull request (`simulator` in `.github/workflows/lamplight.yml`).

## The suites

They test the firmware against `docs/lamplight/spec.md`. T1 to T3 are the unit tests, the code checks and the device build, and T11 is `press check`.

| | File | |
| --- | --- | --- |
| T4 | `test_t04_screens.py` | Each screen against the pixels of the spec, with gray letters and without |
| T5 | `test_t05_actions.py` | Each call to action and each event of the light: the right screen, file and light |
| T6 | `test_t06_text.py`, `prove.py` | The whole text of a book, in order, and how its lines are set |
| T7 | `test_t07_damage.py` | Damaged files, a full card, no card, no clock |
| T8 | `test_t08_random.py` | Random touches, swipes and keys |
| T9 | `test_t09_sleep.py` | Fifty times sleep and wake |
| T10 | `test_t10_light.py` | The log of the light |
| T12 | `test_t12_old_card.py` | A card that the unchanged CrossPoint used |
| T13 | `test_t13_way_back.py` | The way back to CrossPoint |

`test_ink.py`, `test_page.py` and `test_settings.py` test the change of ink, the page frame and old settings files.

### Long runs

T6 for real books. It reads every page by day and at Night, 60 articles in about three minutes. Pictures of real articles stay out of the repository. Its last line names the letters that were drawn as a box, and the report has them for each book as `boxes`.

```sh
python3 test/lampsim/prove.py --part 1/4 --report proof.jsonl --evidence pictures card
```

T8 as the spec asks for it, on a simulator built with `-DLAMPSIM_SANITIZE=ON`, with the seeds 1, 2 and 3:

```sh
LAMPSIM=$PWD/build/lampsim-san/lampsim python3 test/lampsim/test_t08_random.py --actions 5000 --seed 1
```

T12 needs a second simulator with the unchanged firmware. Without it the suite is skipped, on GitHub too.

```sh
cmake -S tools/simulator -B build/lampsim-old -G Ninja -DLAMPSIM_FIRMWARE=<a checkout of CrossPoint> -DLAMPSIM_LIBDEPS=$PWD/.pio/libdeps/x4pro
ninja -C build/lampsim-old
LAMPSIM_OLD=$PWD/build/lampsim-old/lampsim python3 -m unittest discover -s test/lampsim -p "test_t12*"
```

## Tests that are expected to fail

- `@known("Q06")`: the fault is written down in `qa/findings`. When it is repaired the test reports an "unexpected success": take the mark away and close the finding.
- `@waits_for("finish")`: this part of the spec has no firmware yet. When it is merged, take its name out of `NOT_BUILT` in `lampsim.py`.

`LAMPSIM_STRICT=1` turns both marks off and shows every fault.

## Tools

- `lampsim.py`: `ReaderCase` gives each test an empty card and `run_script`. `book` and `Magazine` write small books and a magazine with a catalog.
- `measure.py`: the types and places of the spec, and how to find them on a picture.
- `card_image.py`: changes the card of a simulated reader between two runs.
- `invented.py`: writes a long book of invented text that is hard to set.
- `LAMPSIM_KEEP=<folder>`: keeps the pictures, logs and changed files of each test there.

All text in these tests is invented. Keep it so: no article, no picture from one, and no EPUB goes into the repository.

## What this can't show

Whether a screen looks good: run with `LAMPSIM_KEEP` and look at the pictures. And whether the light is pleasant or flickers, ghosting on the panel, speed, battery life and how much memory is left. Those need a reader.
