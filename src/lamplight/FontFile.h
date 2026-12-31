#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace lamplight {

// True when all tables of a TrueType or OpenType file in memory are there and match their checksums. The font engine
// opens a file that was cut short in copying, and then draws nothing for the letters that are missing.
inline bool isWholeFont(const uint8_t* data, const size_t length) {
  constexpr size_t HEADER = 12;
  constexpr size_t RECORD = 16;  // tag, checksum, offset, length
  // Not "word": Arduino.h defines word(...) as a macro that would replace it.
  const auto be32 = [data](const size_t at) {
    return static_cast<uint32_t>(data[at]) << 24 | static_cast<uint32_t>(data[at + 1]) << 16 |
           static_cast<uint32_t>(data[at + 2]) << 8 | data[at + 3];
  };
  if (length < HEADER || (be32(0) != 0x00010000 && memcmp(data, "OTTO", 4) != 0)) return false;
  const size_t tables = static_cast<size_t>(data[4]) << 8 | data[5];
  if (tables == 0 || length < HEADER + tables * RECORD) return false;
  for (size_t i = 0; i < tables; ++i) {
    const size_t record = HEADER + i * RECORD;
    const size_t offset = be32(record + 8);
    const size_t size = be32(record + 12);
    if (offset > length || size > length - offset) return false;
    uint32_t sum = 0;
    size_t at = 0;
    for (; at + 4 <= size; at += 4) sum += be32(offset + at);
    for (int shift = 24; at < size; ++at, shift -= 8) sum += static_cast<uint32_t>(data[offset + at]) << shift;
    // The font's own checksum, in the third word of this table, was filled in last.
    if (memcmp(data + record, "head", 4) == 0 && size >= 12) sum -= be32(offset + 8);
    if (sum != be32(record + 4)) return false;
  }
  return true;
}

}  // namespace lamplight
