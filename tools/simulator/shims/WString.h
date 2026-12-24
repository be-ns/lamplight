#pragma once
// Arduino String for the host. Same interface and edge cases as the ESP32
// core's String (indexOf returns -1, toInt never throws, ...).

#include <strings.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

#define PROGMEM
#define PGM_P const char*
#define PSTR(s) (s)
class __FlashStringHelper;
#define FPSTR(p) (reinterpret_cast<const __FlashStringHelper*>(p))
#define F(s) (FPSTR(PSTR(s)))

class String {
 public:
  String() = default;
  String(const char* s) : v(s ? s : "") {}
  String(const char* s, unsigned int n) : v(s ? std::string(s, n) : std::string()) {}
  String(const uint8_t* s, unsigned int n) : String(reinterpret_cast<const char*>(s), n) {}
  String(const __FlashStringHelper* s) : String(reinterpret_cast<const char*>(s)) {}
  String(const String&) = default;
  String(String&&) noexcept = default;
  explicit String(char c) : v(1, c) {}
  explicit String(unsigned char n, unsigned char base = 10)
      : v(number(static_cast<unsigned long long>(n), false, base)) {}
  explicit String(int n, unsigned char base = 10) : v(fromSigned(n, base)) {}
  explicit String(unsigned int n, unsigned char base = 10) : v(number(n, false, base)) {}
  explicit String(long n, unsigned char base = 10) : v(fromSigned(n, base)) {}
  explicit String(unsigned long n, unsigned char base = 10) : v(number(n, false, base)) {}
  explicit String(long long n, unsigned char base = 10) : v(fromSigned(n, base)) {}
  explicit String(unsigned long long n, unsigned char base = 10) : v(number(n, false, base)) {}
  explicit String(float n, unsigned int decimals = 2) : v(fromDouble(n, decimals)) {}
  explicit String(double n, unsigned int decimals = 2) : v(fromDouble(n, decimals)) {}

  String& operator=(const String&) = default;
  String& operator=(String&&) noexcept = default;
  String& operator=(const char* s) {
    v = s ? s : "";
    return *this;
  }

  bool reserve(unsigned int n) {
    v.reserve(n);
    return true;
  }
  unsigned int length() const { return static_cast<unsigned int>(v.size()); }
  void clear() { v.clear(); }
  bool isEmpty() const { return v.empty(); }
  explicit operator bool() const { return true; }

  bool concat(const String& s) { return concat(s.c_str(), s.length()); }
  bool concat(const char* s) { return s && concat(s, static_cast<unsigned int>(strlen(s))); }
  bool concat(const char* s, unsigned int n) {
    if (!s) return false;
    v.append(std::string(s, n));
    return true;
  }
  bool concat(const uint8_t* s, unsigned int n) { return concat(reinterpret_cast<const char*>(s), n); }
  bool concat(const __FlashStringHelper* s) { return concat(reinterpret_cast<const char*>(s)); }
  bool concat(char c) {
    v.push_back(c);
    return true;
  }
  template <typename T, typename = decltype(String(static_cast<T>(0), 10u))>
  bool concat(T n) {
    return concat(String(n));
  }
  template <typename T>
  String& operator+=(const T& rhs) {
    concat(rhs);
    return *this;
  }

  int compareTo(const String& s) const { return v.compare(s.v); }
  bool equals(const String& s) const { return v == s.v; }
  bool equals(const char* s) const { return v == (s ? s : ""); }
  bool equalsIgnoreCase(const String& s) const { return v.size() == s.v.size() && strcasecmp(c_str(), s.c_str()) == 0; }
  bool operator==(const String& s) const { return equals(s); }
  bool operator==(const char* s) const { return equals(s); }
  bool operator!=(const String& s) const { return !equals(s); }
  bool operator!=(const char* s) const { return !equals(s); }
  bool operator<(const String& s) const { return v < s.v; }
  bool operator>(const String& s) const { return v > s.v; }
  bool operator<=(const String& s) const { return v <= s.v; }
  bool operator>=(const String& s) const { return v >= s.v; }

  bool startsWith(const String& p) const { return v.compare(0, p.v.size(), p.v) == 0 && v.size() >= p.v.size(); }
  bool startsWith(const String& p, unsigned int at) const {
    return at <= v.size() && v.compare(at, p.v.size(), p.v) == 0;
  }
  bool endsWith(const String& s) const {
    return v.size() >= s.v.size() && v.compare(v.size() - s.v.size(), std::string::npos, s.v) == 0;
  }

  char charAt(unsigned int i) const { return i < v.size() ? v[i] : '\0'; }
  void setCharAt(unsigned int i, char c) {
    if (i < v.size()) v[i] = c;
  }
  char operator[](unsigned int i) const { return charAt(i); }
  char& operator[](unsigned int i) {
    static char dummy;
    if (i >= v.size()) {
      dummy = 0;
      return dummy;
    }
    return v[i];
  }
  void getBytes(unsigned char* out, unsigned int size, unsigned int from = 0) const {
    toCharArray(reinterpret_cast<char*>(out), size, from);
  }
  void toCharArray(char* out, unsigned int size, unsigned int from = 0) const {
    if (!out || !size) return;
    const size_t n = from < v.size() ? std::min<size_t>(size - 1, v.size() - from) : 0;
    if (n) memcpy(out, v.data() + from, n);
    out[n] = '\0';
  }
  const char* c_str() const { return v.c_str(); }
  char* begin() { return v.data(); }
  char* end() { return v.data() + v.size(); }
  const char* begin() const { return v.data(); }
  const char* end() const { return v.data() + v.size(); }

  int indexOf(char c, unsigned int from = 0) const { return pos(v.find(c, from)); }
  int indexOf(const String& s, unsigned int from = 0) const { return pos(v.find(s.v, from)); }
  int lastIndexOf(char c) const { return pos(v.rfind(c)); }
  int lastIndexOf(char c, unsigned int from) const { return pos(v.rfind(c, from)); }
  int lastIndexOf(const String& s) const { return pos(v.rfind(s.v)); }
  int lastIndexOf(const String& s, unsigned int from) const { return pos(v.rfind(s.v, from)); }
  String substring(unsigned int from) const { return substring(from, length()); }
  String substring(unsigned int from, unsigned int to) const {
    if (from > to) std::swap(from, to);
    if (from >= v.size()) return String();
    to = std::min<unsigned int>(to, length());
    return String(v.data() + from, to - from);
  }

  void replace(char a, char b) {
    for (char& c : v)
      if (c == a) c = b;
  }
  void replace(const String& a, const String& b) {
    if (a.v.empty()) return;
    for (size_t at = 0; (at = v.find(a.v, at)) != std::string::npos; at += b.v.size()) v.replace(at, a.v.size(), b.v);
  }
  void remove(unsigned int i) { remove(i, static_cast<unsigned int>(-1)); }
  void remove(unsigned int i, unsigned int n) {
    if (i < v.size() && n) v.erase(i, n);
  }
  void toLowerCase() {
    for (char& c : v) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  }
  void toUpperCase() {
    for (char& c : v) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
  }
  void trim() {
    size_t a = 0, b = v.size();
    while (a < b && isspace(static_cast<unsigned char>(v[a]))) ++a;
    while (b > a && isspace(static_cast<unsigned char>(v[b - 1]))) --b;
    v = v.substr(a, b - a);
  }

  long toInt() const { return atol(c_str()); }
  float toFloat() const { return static_cast<float>(toDouble()); }
  double toDouble() const { return atof(c_str()); }

 private:
  std::string v;

  static int pos(size_t p) { return p == std::string::npos ? -1 : static_cast<int>(p); }
  static std::string number(unsigned long long n, bool negative, unsigned char base) {
    if (base < 2 || base > 36) base = 10;
    std::string out;
    do {
      out.insert(out.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[n % base]);
      n /= base;
    } while (n);
    return negative ? "-" + out : out;
  }
  static std::string fromSigned(long long n, unsigned char base) {
    return n < 0 ? number(0ULL - static_cast<unsigned long long>(n), true, base)
                 : number(static_cast<unsigned long long>(n), false, base);
  }
  static std::string fromDouble(double n, unsigned int decimals) {
    char buf[352];
    snprintf(buf, sizeof(buf), "%.*f", static_cast<int>(decimals), n);
    return buf;
  }
};

class StringSumHelper : public String {
 public:
  using String::String;
  StringSumHelper(const String& s) : String(s) {}
};

template <typename T>
inline String operator+(const String& a, const T& b) {
  String out(a);
  out.concat(b);
  return out;
}
inline String operator+(const char* a, const String& b) {
  String out(a);
  out.concat(b);
  return out;
}
inline bool operator==(const char* a, const String& b) { return b.equals(a); }
inline bool operator!=(const char* a, const String& b) { return !b.equals(a); }

extern const String emptyString;
