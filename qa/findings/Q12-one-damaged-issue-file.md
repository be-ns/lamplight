# Q12: One damaged catalog file hides the issues of the magazine

Screen: Issues  
Level: Major  
State: fixed

## Steps

1. Damage `.catalog/<key>.json` of the newest issue (cut it, or empty it).
2. Tap the magazine on Home.

## What happens

Instead of the issues there is one flat list of the articles. The articles of the damaged issue are not in it: 12 of 15 are left. The files of the other issues are whole, and so is `index.json`.

## What the spec says

T7: Home opens each time, and the message says what happened. data.safety: use the defaults and continue. One bad file should cost one issue at most.

## Evidence

`Q12.png`, before and after

Test: `test_t07_damage.Catalog.test_one_broken_issue_does_not_hide_the_others` in `test/lampsim`.

## Where to look

`LampShelf` takes the magazine for a plain folder when the newest issue doesn't open: `catalog.open(source) && issue.open(...)`. Without any catalog the flat list has all 15, so in the case above it seems to come from what is left of the catalog.
