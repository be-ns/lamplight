# Q05: A damaged book does not open, and nothing says why

Screen: Home  
Level: Major  
State: closed

## Steps

1. Put a book on the card whose file is cut short or empty (a copy that was stopped does this).
2. Tap it on Home or in a list.

## What happens

"Indexing" shows for a moment, then the same screen is back. A second tap does the same again. The book stays first on Home.

## What the spec says

T7, damaged and missing files: the message says what happened.

## Evidence

`Q05.png`: 0.7 s after the tap, and 3 s later

Test: `test_t07_damage.Books.test_the_reader_says_that_a_book_is_damaged` in `test/lampsim`.

## Where to look

`EpubReaderActivity` goes back when the book doesn't load. A file that is gone already has a message ("This file is not on the card. It left the list."), and a damaged one can have one in the same place.
