#pragma once

#if LAMPLIGHT

// Safe mode. Three crashes in a row start CrossPoint's own screens instead.
namespace lamplight {
// Call once setup() knows it is not in recovery mode.
void bootBegin(bool crashed);
// Every main loop pass: a minute of normal use clears the count.
void bootTick();
bool enabled();
}  // namespace lamplight

#endif
