# Lamplight

A quiet reading firmware for the Xteink X4 Pro: text first, one touch for dark, no scores.

Lamplight is a fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader). CrossPoint's community wrote the reader, the drivers' foundations and nearly all the code here. Lamplight changes the screens, the type and the light. It is not affiliated with CrossPoint; please don't send Lamplight problems to them.

## Status

**New. The firmware builds and runs on the simulator. It has never run on a reader.**

| Part | State |
| --- | --- |
| Reading fonts (day, night and display cuts) | Build script works: `tools/press/fonts.py` |
| Light, one-tap Night, safe mode after three crashes | Tested on the computer, never run on a reader |
| Type: whole-paragraph line breaking, page frame, drop cap, footnotes | Tested on the simulator, never run on a reader |
| Screens: Home, issues, reading, finishing, passages | Tested on the simulator, never run on a reader |
| `press`, which turns articles and notes into EPUBs | Run once on the real magazine: 243 of 259 articles built. The other 16 are on no issue page: [tools/press](tools/press/README.md) |

The `x4pro` build is CrossPoint at commit `8be00a4d` with Lamplight on top. The other devices build as plain CrossPoint.

To install it, follow [docs/lamplight/install.md](docs/lamplight/install.md). Read it to the end first.

## Using it

| To | Do this |
| --- | --- |
| Turn the page | Tap, swipe or use the side keys. The left third of the page goes back |
| Open the reading menu | Tap the middle of the page |
| Switch Night on or off | Tap the Home key while reading or on Home |
| Go Home | Hold the Home key |
| Change the light | Swipe down from the top. While reading with the light on, slide along the left edge for brightness, the right edge for warmth |
| Keep a passage | Hold on a word, drag to the end, then tap Keep |
| Update firmware or move files | Settings, Card and connections |

## The idea

1. Text comes first.
2. You see pieces and passages, never files and folders.
3. One touch for dark, with no flash.
4. Time left, never a percentage, a streak or a count of what you haven't read.
5. One small surprise.

The full design is in [docs/lamplight/spec.md](docs/lamplight/spec.md). Choices made along the way are in [docs/lamplight/decisions.md](docs/lamplight/decisions.md).

## Build

```sh
git clone --recursive https://github.com/be-ns/lamplight
cd lamplight
pio run -e x4pro
```

This uses PlatformIO with the pioarduino platform, as CrossPoint does. Unit tests: `pio run -t unit-tests`.

No reader at hand? `tools/simulator` runs the firmware on Linux and takes screenshots.

Fonts need Python 3 with `fonttools`:

```sh
python3 tools/press/fonts.py card/.fonts
```

## Before you flash anything

Copy your reader's flash first, and know the way back: hold the lower side key and power to open the card installer. Some X4 Pro units are locked to signed or approved firmware. You flash at your own risk.

## Contributing

Take it, change it, ship your own. New code goes in `src/lamplight/` behind `LAMPLIGHT=1`, and edits to CrossPoint's files stay small so that upstream changes still merge.

Never commit article text, article images or built EPUB files. `press` output is for your own reading.

## License

CrossPoint's code and Lamplight's are [MIT](LICENSE). The compiled firmware is GPLv3, because it includes wolfSSL. Fonts are under the SIL Open Font License. See [licenses/README.md](licenses/README.md).
