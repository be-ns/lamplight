#pragma once
#include <Arduino.h>
class MD5Builder {
 public:
  void begin();
  void add(const uint8_t* data, size_t n);
  void add(const char* s) { add(reinterpret_cast<const uint8_t*>(s), strlen(s)); }
  void add(const String& s) { add(reinterpret_cast<const uint8_t*>(s.c_str()), s.length()); }
  void calculate();
  void getBytes(uint8_t* out) const { memcpy(out, digest, 16); }
  void getChars(char* out) const;
  String toString() const;

 private:
  void block(const uint8_t* p);
  uint32_t state[4];
  uint64_t total;
  uint8_t pending[64];
  uint8_t digest[16];
};
