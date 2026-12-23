#pragma once

#include <cstdint>

namespace fake {
inline int64_t clock = 0;
}

namespace readingSessionLog {
inline int64_t clockNow(bool* = nullptr) { return fake::clock; }
}  // namespace readingSessionLog
