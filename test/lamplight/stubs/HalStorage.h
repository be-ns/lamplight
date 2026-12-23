#pragma once

// The library builder's fake card, with the calls that Lamplight adds.
#define HalStorage FakeCard
#include "../../library_builder/stubs/HalStorage.h"
#undef Storage
#undef HalStorage

namespace fake {
inline bool powerCut = false;  // in the middle of replaceFile()
}

class HalStorage : public FakeCard {
 public:
  static HalStorage& getInstance() {
    static HalStorage storage;
    return storage;
  }
  // The same steps as the one in the SDK, which can lose power between two of them.
  bool replaceFile(const char* temp, const char* path) {
    const std::string backup = std::string(path) + ".bak";
    if (exists(backup.c_str())) {
      remove(path);
      rename(backup.c_str(), path);
    }
    const bool previous = exists(path);
    if (previous && !rename(path, backup.c_str())) return false;
    if (fake::powerCut) return false;
    if (!rename(temp, path)) {
      if (previous) rename(backup.c_str(), path);
      return false;
    }
    return !previous || remove(backup.c_str());
  }
};

#define Storage HalStorage::getInstance()
