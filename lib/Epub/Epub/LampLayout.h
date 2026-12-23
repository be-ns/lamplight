#pragma once

#if LAMPLIGHT

namespace lamplight {
// Lamplight's page: its fonts, frame, line breaker and line grid. Safe mode turns it
// off once at boot, before anything is laid out, and CrossPoint's own page returns.
inline bool layoutOn = true;
}  // namespace lamplight

#endif
