#pragma once
#include "WString.h"
class base64 {
 public:
  static String encode(const uint8_t* data, size_t n);
  static String encode(const String& s) { return encode(reinterpret_cast<const uint8_t*>(s.c_str()), s.length()); }
};
