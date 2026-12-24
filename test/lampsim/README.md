# Tests on the simulated reader

These run the real firmware in `lampsim` (see `tools/simulator`) with scripts of touches, then check the pixels on the glass, the refreshes and the files on the card. Linux only.

```sh
python3 tools/press/fonts.py card/.fonts
LAMPSIM=build/lampsim/lampsim LAMPFONTS=card python3 -m unittest discover -s test/lampsim
```

Without the two variables every test is skipped.

They can't show ghosting, flicker, speed or memory limits. Those need a reader.
