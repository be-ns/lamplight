#pragma once
#include <cstdint>
#include <cstdio>

#include "WString.h"
class IPAddress {
 public:
  IPAddress() = default;
  IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) : v{a, b, c, d} {}
  IPAddress(uint32_t raw) : v{uint8_t(raw), uint8_t(raw >> 8), uint8_t(raw >> 16), uint8_t(raw >> 24)} {}
  operator uint32_t() const { return v[0] | (v[1] << 8) | (v[2] << 16) | (uint32_t(v[3]) << 24); }
  uint8_t operator[](int i) const { return v[i]; }
  uint8_t& operator[](int i) { return v[i]; }
  bool operator==(const IPAddress& o) const { return uint32_t(*this) == uint32_t(o); }
  bool fromString(const char* s) {
    unsigned a, b, c, d;
    if (sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || (a | b | c | d) > 255) return false;
    *this = IPAddress(uint8_t(a), uint8_t(b), uint8_t(c), uint8_t(d));
    return true;
  }
  String toString() const {
    char s[16];
    snprintf(s, sizeof(s), "%u.%u.%u.%u", v[0], v[1], v[2], v[3]);
    return String(s);
  }

 private:
  uint8_t v[4] = {};
};
