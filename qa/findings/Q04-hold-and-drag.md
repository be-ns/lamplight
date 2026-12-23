# Q04: Hold and drag in one movement marks only the first word

Screen: Reader page  
Level: Major  
State: fixed

## Steps

1. Open an article.
2. Hold a word for 800 ms and, without lifting, drag to another word two lines below.

## What happens

Only the word under the first touch is marked. The rest of the movement is ignored. To mark more, the finger has to leave the glass and drag one of the two handles. A quick drag of a handle fails too: in 600 ms it moves the mark by one word, and only at 1200 ms or slower does it follow the finger.

## What the spec says

objects.passage.keep: "hold on a word 500 ms, then drag".

## Evidence

`Q04.png`

Test: `test_t05_actions.Passage.test_hold_and_drag_in_one_movement` in `test/lampsim`.

## Where to look

`ClipSelectionActivity` ignores the touch that opened it (`ignoreInitialTouch`) until it ends.
