#pragma once

#if LAMPLIGHT

// Safe mode. Three crashes in a row start CrossPoint's own screens instead.
namespace lamplight {
// Call once setup() knows it is not in recovery mode. `wanted` is the switch in Settings.
void bootBegin(bool crashed, bool wanted);
// Every main loop pass: a minute away from the crash report clears the count.
void bootTick(bool onCrashReport);
bool enabled();
// True in safe mode and in recovery, and until setup() knows which start it is. What crashed may be a file on
// the card, so such a start draws with what the firmware carries.
bool troubledStart();
// Forgets the crashes, so that the next start tries Lamplight again.
void forgetCrashes();
}  // namespace lamplight

#endif
