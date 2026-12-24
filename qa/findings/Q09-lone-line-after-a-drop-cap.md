# Q09: The last line of a paragraph with a drop cap can stand alone on the next page

Screen: Reader page  
Level: Minor  
State: fixed

## Steps

1. Open a chapter whose first paragraph has a drop cap and is one line longer than the page.
2. Turn the page.

## What happens

The last line stands alone at the top. This happens in 15 of 240 articles, on page 3 in 13 of them, because every article opens with a drop cap. In two invented books it is 6 of 80 chapters, and each time the paragraph has a drop cap.

## What the spec says

T6: no single line of a paragraph alone.

## Evidence

`Q09.png`

Test: `test_t06_text.Books.test_no_lone_line_after_a_page_with_a_drop_cap` in `test/lampsim`.

## Where to look

`ChapterHtmlSlimParser::linesToCarry` leaves out paragraphs with a drop cap. That is right for the lines beside the cap, not for the lines below it.

## Fix

The lines below the letter now break like any other lines, so one of them goes along with the last line. The lines beside the letter only move with it: a paragraph of those lines and one more goes to the next page whole, with its heading.
