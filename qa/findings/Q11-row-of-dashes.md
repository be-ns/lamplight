# Q11: A long row of dashes runs off the glass

Screen: Reader page  
Level: Minor  
State: fixed

## Steps

1. Open an old plain-text book with tables drawn with dashes (`+-------+`), or any word made of more than about 45 dashes.

## What happens

The row isn't cut at the margin. It goes on past the right edge of the glass, and what is past the edge can't be seen. No letters are lost, only dashes.

## What the spec says

No ink outside x 21 to 459.

## Evidence

`Q11.png`

Test: `test_t06_text.Books.test_a_row_of_dashes_ends_at_the_margin` in `test/lampsim`.

## Where to look

The breaker seems to take each dash as a place to break after, and then keeps the row together.
