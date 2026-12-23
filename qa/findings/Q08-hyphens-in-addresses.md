# Q08: A hyphen is added where a web address or a number is cut

Screen: Reader page  
Level: Major  
State: fixed

## Steps

1. Open an article and turn to its Sources.
2. Or open a table with narrow cells and prices like $8.03 1/2.

## What happens

A long address is cut wherever the line is full, and a hyphen is added at each cut. The address on the page is then not the address in the file, and nobody can tell which hyphens belong to it. A price in a narrow cell became "$8.-" and "03 1/2". In 240 articles, three hyphens stand in a row at 2,322 lines, and 3,180 last lines are only the end of a word. In the 62 articles where every such place was looked at, all came from these cuts.

## What the spec says

T6: no word changed, never three hyphens in a row, no last line that is only the end of a word.

## Evidence

`Q08.png`

Test: `test_t06_text.Books.test_no_hyphen_is_added_to_an_address_or_a_number` in `test/lampsim`.

## Where to look

Cut addresses without a sign, best after / . ? & = - _ and never inside a number. The hyphen between two letters of a word is right.
