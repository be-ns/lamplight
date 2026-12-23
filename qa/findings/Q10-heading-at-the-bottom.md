# Q10: A heading of five lines can stay at the bottom of a page without its text

Screen: Reader page  
Level: Minor  
State: fixed

## Steps

1. Open a chapter with a heading of five or more lines (or several headings in a row) near the bottom of a page.
2. The paragraph below it has three lines, and only two of them have room.

## What happens

The paragraph moves to the next page as a whole, and the heading stays. Seen once in the 4,671 pages of five books, never in the 13,398 pages of the articles.

## What the spec says

T6: no heading at the bottom of a page.

## Evidence

`Q10.png`

Test: `test_t06_text.Books.test_a_long_heading_takes_the_text_below_it_along` in `test/lampsim`.

## Where to look

`MAX_CARRIED_LINES` is 6 in `ChapterHtmlSlimParser.h`: five lines of heading and two of text are one too many.
