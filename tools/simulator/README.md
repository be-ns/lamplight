# lampsim

Runs the Lamplight firmware on Linux as an Xteink X4 Pro, without a window. A script presses the keys and touches the screen; the simulator writes screenshots and a log.

It compiles the real `src/`, `lib/` (with the real `lib/hal`) and the FreeInk SDK drivers. Only the layer under them is new: the Arduino and ESP-IDF calls in `shims/`, and in `src/` the chips behind them (panel controller, touch controller, clock, battery gauge, SD card).

## Build

You need g++ 13 or newer with 32-bit support, CMake 3.22, Ninja or Make, and Python 3.

```sh
sudo apt-get install g++-multilib cmake ninja-build
cmake -S tools/simulator -B build/lampsim -G Ninja
ninja -C build/lampsim -j3
```

The libraries come from `.pio/libdeps/x4pro`, so build `env:x4pro` once first, or pass `-DLAMPSIM_LIBDEPS=<path>`. They must carry the patches that build applies. The i18n, web page and font headers are made by the scripts the device build uses; it does not matter which of the two builds runs first.

| Option | Default | |
| --- | --- | --- |
| `LAMPSIM_FIRMWARE` | `../..` | the firmware to build, so one simulator can serve several worktrees |
| `LAMPSIM_LIBDEPS` | `.pio/libdeps/x4pro` in that firmware | downloaded libraries |
| `LAMPSIM_SANITIZE` | `OFF` | address and undefined-behaviour sanitizers |
| `LAMPSIM_32BIT` | `ON` | `size_t`, `long` and pointers as wide as on the ESP32 |
| `LAMPSIM_VERSION` | `simulator` | the version the firmware shows |

## Run

```sh
build/lampsim/lampsim --card DIR --script FILE [--out DIR] [--first-boot-time EPOCH] [--continue]
```

- `--card`: this folder becomes the SD card. It is copied into an image and never written to.
- `--out`: default `lampsim-out`. Holds the screenshots, `events.jsonl`, `serial.log`, `nvs.txt`, the card image and `card-changes/`, the files the firmware added or changed.
- `--first-boot-time`: seconds since 1970 for the clock chip. Without it the clock is not set.
- `--continue`: cut and restore the power of the device in `--out`, or leave it asleep if it was, and run the next script on it. Without it each run starts with a blank device.

The exit code is 0 when the script ran to its end. Try it with a card that holds at least one EPUB:

```sh
build/lampsim/lampsim --card my-card --script tools/simulator/examples/first-look.lamp --out out
```

## Script

One command a line, `#` starts a comment. Coordinates are pixels of the upright screen, 480x800 from the top left. Times are milliseconds.

| Command | |
| --- | --- |
| `wait MS` | let time pass |
| `idle` | wait until the panel, the light and the card have been quiet for 400 ms |
| `tap X Y` | touch for 60 ms |
| `hold X Y MS` | touch and hold |
| `drag X1 Y1 X2 Y2 MS` | swipe or drag |
| `drag2 X1 Y1 X2 Y2 HOLD MS` | hold for HOLD, then drag for MS |
| `home`, `home_hold [MS]` | the Home key, 80 or 1200 ms |
| `key up\|down\|power [MS]` | a side key, 100 ms |
| `cmd TEXT` | send `CMD:TEXT` over serial |
| `shot NAME` | save `NAME.png` |
| `text NAME` | save `NAME.text.jsonl`, the text on the glass |
| `sleep` | hold Power until the device is in deep sleep |
| `wake [down]` | hold Power while asleep, with the Down key for the card installer |
| `crash` | restart as after a panic |
| `clock SECONDS` | set the clock forward; no time passes for the firmware |
| `battery PERCENT` | charge of the battery from now on, 80 at the start |

While the device sleeps, touches and keys other than Power are logged as `ignored`. A device that falls asleep during a `wait` stays asleep for the rest of it.

## What you get

**Screenshots** show the glass, not the frame buffer: 480x800, 8-bit gray, with the refreshes that finished so far, including gray passes and inversion. A shot during a refresh shows the image before it. Image grays are 0, 89, 204 and 255, the values the driver aims for. The one gray of antialiased text is drawn as 128, which is a guess.

**NAME.text.jsonl** lists the text of the last finished refresh, one object a line in the order it was drawn: `x` and `baseline` in screen pixels, `font` (the id the firmware passed), `style` (the bits of `EpdFontFamily::Style`, 1 is bold and 2 italic), `black` and `text`. `drawn_font` appears when another font stood in, `scale` (of 256) on drop caps, and `boxes` holds the characters of the text that the font has no glyph for and shows as its box for unknown characters. A book page has one line per word. The list starts anew when the firmware clears the frame, so text under a popup is still in it. Text turned sideways is not.

**events.jsonl** has one object a line: `t` in milliseconds since the first power on, `boot`, `type` and more.

| `type` | |
| --- | --- |
| `boot` | `reason`: power_on, wake, software, panic |
| `refresh` | `mode`, `start`, `nominal_ms`, `changed` pixels and the `region` [x, y, w, h] they are in; written when the refresh ends |
| `light` | frontlight PWM: `hz`, `bits`, `cool`, `warm` |
| `sleep`, `shot`, `text`, `clock_set`, `ignored` | |
| `log_error` | a firmware log line with `[ERR]` |
| `panel_unknown_waveform`, `panel_write_while_busy` | the panel was driven in a way the simulator does not know, or too early |
| `firmware_deadlock`, `error` | something is wrong; the exit code is not 0 |

Refresh modes: `full`, `half`, `fast`, `turn` (page turn, changed pixels only), `text*` (page with antialiasing), `gray_overlay`, `gray_image`.

Time is virtual. All tasks run on one thread, and the clock moves only when every task waits, so an hour of `wait` takes no time and the same card, script and `--first-boot-time` give the same bytes. File times are part of the card: copy it with `cp -a`. Panel, card and touch take about as long as on the device; code itself takes none. If the firmware crashes, the simulator prints a trace and stops. Turn an address into a line with `addr2line -Cfe build/lampsim/lampsim ADDRESS`.

## What it cannot prove

- **Light and flicker**: `light` events are what the firmware asked for, not what an LED does.
- **Ghosting and contrast**: every refresh here is perfect.
- **Speed**: panel times are nominal and code is free. A slow layout looks instant.
- **Memory**: the firmware is told a fixed amount of free heap. Nothing runs out, and stack overflows and races between tasks that need real preemption do not show.
- **Radio**: Wi-Fi finds no networks, the hotspot has no visitors, HTTP requests fail, no Bluetooth remote answers.
- **USB Drive and updates**: the cable is never connected; flash writes fail.
- **Protected books**: there are no ciphers, so they do not open.
- **Vector code**: image routines run in C++, not the ESP32-S3 assembly.
- **Charging**: the battery holds the charge that the script gives it.
