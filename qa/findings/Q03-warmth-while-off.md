# Q03: Warmth can't be changed while the light is off

Screen: Light sheet  
Level: Major  
State: fixed

## Steps

1. Open an article with the light off.
2. Swipe down from the top edge.
3. Tap the right end of the Warmth track.
4. Turn the light on with a tap on the Light track.

## What happens

The tap on Warmth does nothing. The value and the knob don't move, and nothing is saved. With the light on, the same tap works.

## What the spec says

The sheet shows Warmth as a control at all times, and light.json keeps `warmth` on its own. A touch must change the value, so that the light has the chosen color when it goes on.

## Evidence

`Q03.png`, after the tap: the knob is still at 6 of 10

Test: `test_t05_actions.Light.test_warmth_while_the_light_is_off` in `test/lampsim`.

## Where to look

`LightState::setByHand` returns early when the light step is 0 and drops the warmth with it.

## Fixed

A warmth moved on the sheet while the light is off is kept for later (`LightState::setByHand(LightOutput)`, which uses `chooseForLater`). The light stays off, the value and the knob move, and `light.json` is saved.
