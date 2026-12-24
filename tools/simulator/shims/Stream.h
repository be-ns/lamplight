#pragma once
#include "Print.h"

unsigned long millis();
void delay(uint32_t ms);

class Stream : public Print {
 public:
  virtual int available() = 0;
  virtual int read() = 0;
  virtual int peek() = 0;

  void setTimeout(unsigned long ms) { timeoutMs = ms; }
  unsigned long getTimeout() const { return timeoutMs; }

  virtual size_t readBytes(char* out, size_t n) {
    size_t done = 0;
    while (done < n) {
      const int c = timedRead();
      if (c < 0) break;
      out[done++] = static_cast<char>(c);
    }
    return done;
  }
  virtual size_t readBytes(uint8_t* out, size_t n) { return readBytes(reinterpret_cast<char*>(out), n); }
  virtual String readString() {
    String s;
    for (int c = timedRead(); c >= 0; c = timedRead()) s += static_cast<char>(c);
    return s;
  }
  String readStringUntil(char end) {
    String s;
    for (int c = timedRead(); c >= 0 && c != end; c = timedRead()) s += static_cast<char>(c);
    return s;
  }

 protected:
  unsigned long timeoutMs = 1000;
  int timedRead() {
    const unsigned long start = millis();
    do {
      const int c = read();
      if (c >= 0) return c;
      delay(1);
    } while (millis() - start < timeoutMs);
    return -1;
  }
};
