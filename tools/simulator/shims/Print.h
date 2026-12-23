#pragma once
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "WString.h"

#define DEC 10
#define HEX 16
#define OCT 8
#define BIN 2

class Print;
class Printable {
 public:
  virtual ~Printable() = default;
  virtual size_t printTo(Print& p) const = 0;
};

class Print {
 public:
  virtual ~Print() = default;
  int getWriteError() const { return writeError; }
  void clearWriteError() { writeError = 0; }

  virtual size_t write(uint8_t) = 0;
  size_t write(const char* s) { return s ? write(reinterpret_cast<const uint8_t*>(s), strlen(s)) : 0; }
  virtual size_t write(const uint8_t* data, size_t n) {
    size_t done = 0;
    while (n--) {
      if (!write(*data++)) break;
      ++done;
    }
    return done;
  }
  size_t write(const char* data, size_t n) { return write(reinterpret_cast<const uint8_t*>(data), n); }
  virtual int availableForWrite() { return 0; }
  virtual void flush() {}

  size_t printf(const char* format, ...) __attribute__((format(printf, 2, 3))) {
    va_list args;
    va_start(args, format);
    const size_t n = vprintf(format, args);
    va_end(args);
    return n;
  }
  size_t vprintf(const char* format, va_list args) {
    va_list copy;
    va_copy(copy, args);
    const int n = vsnprintf(nullptr, 0, format, copy);
    va_end(copy);
    if (n <= 0) return 0;
    std::string buf(static_cast<size_t>(n) + 1, '\0');
    vsnprintf(buf.data(), buf.size(), format, args);
    return write(reinterpret_cast<const uint8_t*>(buf.data()), static_cast<size_t>(n));
  }

  size_t print(const char* s) { return write(s); }
  size_t print(const String& s) { return write(s.c_str(), s.length()); }
  size_t print(const __FlashStringHelper* s) { return write(reinterpret_cast<const char*>(s)); }
  size_t print(const Printable& p) { return p.printTo(*this); }
  size_t print(char c) { return write(static_cast<uint8_t>(c)); }
  template <typename T, typename = std::enable_if_t<std::is_integral_v<T>>>
  size_t print(T n, int format = DEC) {
    return print(String(n, static_cast<unsigned char>(format)));
  }
  size_t print(double n, int digits = 2) { return print(String(n, static_cast<unsigned int>(digits))); }
  size_t println() { return write("\r\n"); }
  template <typename T>
  size_t println(const T& v) {
    const size_t n = print(v);
    return n + println();
  }
  template <typename T>
  size_t println(const T& v, int format) {
    const size_t n = print(v, format);
    return n + println();
  }

 protected:
  void setWriteError(int e = 1) { writeError = e; }

 private:
  int writeError = 0;
};
