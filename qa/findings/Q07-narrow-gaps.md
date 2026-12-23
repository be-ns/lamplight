# Q07: A few word gaps are 5 px wide

Screen: Reader page  
Level: Minor  
State: open

## Steps

1. Run `python3 test/lampsim/prove.py` on a few articles at 15 pt.

## What happens

More than half of the articles have a line with a gap of 5 px: 243 lines in 145 of 240 articles, 182 in 5 books. Never less than 5.

## What the spec says

T6: no word gap under 6 px at 15 pt.

## Evidence

`Q07.png`, the line at y 470

Test: `test_t06_text.Books.test_no_narrow_gap` in `test/lampsim`.

## Where to look

The space of the font is 6.09 px. The line breaker may shrink it by a tenth (`totalfit::justified`), and then the start of the next word is rounded to a whole pixel.
