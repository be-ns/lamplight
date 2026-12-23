#pragma once

#include <Epub/BookMetadataCache.h>

#include <string>

namespace fake {
inline std::string cacheFolder;
}

class Epub {
 public:
  static std::string findCachePath(const std::string&, const char*) { return fake::cacheFolder; }
};
