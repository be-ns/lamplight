# Q13: On a full card, places and Passages are not saved, and nothing says so

Screen: Reader page  
Level: Major  
State: open

## Steps

1. Fill the card completely.
2. Open an article, turn a few pages, and keep a Passage.
3. Let the reader sleep and wake it.

## What happens

The reader opens the page from before the card was full. The Passage isn't there: after a tap on Clip the page comes back without a mark and without a word. What was saved earlier is not damaged, and with room on the card all works again.

## What the spec says

T7: the message says what happened. One message at the first failed save would do.

## Evidence

`Q13.png`: a Passage before and after the tap on Clip

Test: `test_t07_damage.Card.test_the_reader_says_that_the_card_is_full` in `test/lampsim`.

## Where to look

The log has the errors: "Short write saving progress", "Failed to write state.json". Nothing carries them to the screen.
