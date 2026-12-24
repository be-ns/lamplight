# Lamplight

A quiet reading firmware for the Xteink X4 Pro: text first, one touch for dark, no scores.

Lamplight is a fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader). CrossPoint's community wrote the reader, the drivers' foundations and nearly all the code here. Lamplight changes the screens, the type and the light. It is not affiliated with CrossPoint; please don't send Lamplight problems to them.

## Status

**Early. There is no Lamplight firmware to install yet.**

| Part | State |
| --- | --- |
| Reading fonts (day, night and display cuts) | Build script works: `tools/press/fonts.py` |
| Light: 24 steps, one-tap Night, fades | Written, unit tested, never run on a reader |
| Safe mode after three crashes | Written, unit tested, never run on a reader |
| Line breaking for whole paragraphs, hanging punctuation | Written, tested with Alegreya's widths and on the simulator, never run on a reader |
| Day and night ink, page frame, line grid, drop cap | Written, tested, run on the simulator, never run on a reader |
| Screens, reading queue | Specified, not written |
| `press`, which turns articles and notes into EPUBs | Works on an invented magazine, not yet run on the real site: `tools/press/README.md` |

For now, the `x4pro` build is CrossPoint at commit `8be00a4d` with Lamplight's light and page. The other devices build as plain CrossPoint.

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
