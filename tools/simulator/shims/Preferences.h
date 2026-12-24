#pragma once
#include <Arduino.h>

#include "nvs.h"
class Preferences {
 public:
  ~Preferences() { end(); }
  bool begin(const char* space, bool readOnly = false, const char* = nullptr);
  void end();
  bool clear();
  bool remove(const char* key);
  bool isKey(const char* key);
  size_t putBytes(const char* key, const void* v, size_t n);
  size_t getBytes(const char* key, void* v, size_t max);
  size_t getBytesLength(const char* key);
  size_t putString(const char* key, const char* v);
  size_t putString(const char* key, const String& v) { return putString(key, v.c_str()); }
  String getString(const char* key, const String& fallback = String());
  size_t getString(const char* key, char* v, size_t max);
#define SIM_PREF(Name, Type)                                                              \
  size_t put##Name(const char* key, Type v) { return put(key, #Name[0], &v, sizeof(v)); } \
  Type get##Name(const char* key, Type fallback = 0) {                                    \
    Type v;                                                                               \
    return get(key, &v, sizeof(v)) ? v : fallback;                                        \
  }
  SIM_PREF(Char, int8_t)
  SIM_PREF(UChar, uint8_t)
  SIM_PREF(Short, int16_t)
  SIM_PREF(UShort, uint16_t)
  SIM_PREF(Int, int32_t)
  SIM_PREF(UInt, uint32_t)
  SIM_PREF(Long, int32_t)
  SIM_PREF(ULong, uint32_t)
  SIM_PREF(Long64, int64_t)
  SIM_PREF(ULong64, uint64_t)
  SIM_PREF(Float, float)
  SIM_PREF(Double, double)
  SIM_PREF(Bool, bool)
#undef SIM_PREF

 private:
  size_t put(const char* key, char type, const void* v, size_t n);
  bool get(const char* key, void* v, size_t n);
  nvs_handle_t handle = 0;
  bool readOnly = false;
};
