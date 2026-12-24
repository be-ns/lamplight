#pragma once
#include "Stream.h"
class StreamString : public Stream, public String {
 public:
  size_t write(uint8_t c) override { return concat(static_cast<char>(c)) ? 1 : 0; }
  size_t write(const uint8_t* s, size_t n) override {
    for (size_t i = 0; i < n; ++i) write(s[i]);
    return n;
  }
  int available() override { return static_cast<int>(length()); }
  int read() override {
    if (!length()) return -1;
    const char c = charAt(0);
    remove(0, 1);
    return static_cast<uint8_t>(c);
  }
  int peek() override { return length() ? static_cast<uint8_t>(charAt(0)) : -1; }
};
