# Q06: Far more than 15 percent of the lines have wide gaps

Screen: Reader page  
Level: Major  
State: open

## Steps

1. Run `python3 test/lampsim/prove.py` on any set of books at 15 pt.
2. Read the line "justified lines with a gap over 18 px".

## What happens

Every one of the 240 articles and 5 books is over the limit. Articles: 22 to 44 percent, half of them over 34. Of all their justified lines, 57,177 of 168,413 (34 percent). Two novels: 22 and 27 percent. An old treatise: 22 percent. Two invented books: 35 percent.

## What the spec says

T6: at most 15 percent of the justified lines have a gap over 18 px.

## Evidence

`Q06.png`, a page of invented text where 15 of 20 lines have such a gap

Test: `test_t06_text.Books.test_even_lines` in `test/lampsim`.

## Where to look

The column holds about 33 letters. A space is 6 px wide at 15 pt, and a gap of 18 px is three spaces. The line breaker already picks good breaks and hyphens (22 percent of the lines end in one), so better breaks alone can't halve this. What could: a ragged right edge when a line would need such a gap, a little room between letters, or another limit. That is a decision about the design, not a bug in the code.
