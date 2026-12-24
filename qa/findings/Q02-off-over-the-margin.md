# Q02: The word "off" on the light sheet passes the margin

Screen: Light sheet  
Level: Minor  
State: fixed

## Steps

1. Open an article with the light off.
2. Swipe down from the top edge.

## What happens

The value "off" beside Light is set in italics up to x 452, and the end of its last letter has ink to x 456.

## What the spec says

visual_rules: no text leaves x 28 to 452. Only hanging punctuation can.

## Evidence

`Q02.png`, top right, y 140 to 142

Test: `test_t04_screens.LightSheet.test_the_words_stay_in_the_column` in `test/lampsim`.

## Where to look

The width of the word is its advance. An italic f reaches past it.

## Fixed

`LampPen::text` now puts the right edge of right-aligned text where its ink ends, read from the boxes of the glyphs, so every right-aligned value on Lamplight's screens is covered. "off" ends at x 451.
