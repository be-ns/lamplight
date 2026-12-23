#pragma once

#include <cstdint>
#include <string>

#include "Epub.h"

// Ten page images.
struct Xtc {
  Xtc(const std::string&, const char*) {}
  std::string getCachePath() const { return fake::cacheFolder; }
  bool load() { return true; }
  uint32_t getPageCount() const { return 10; }
  uint8_t calculateProgress(const uint32_t page) const { return static_cast<uint8_t>((page + 1) * 10); }
};
