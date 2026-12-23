#pragma once

#include <cstdint>
#include <cstdlib>
#include <memory>

namespace fake {
inline bool noMemory = false;
}

struct HalMemory {
  struct Free {
    void operator()(uint8_t* block) const { free(block); }
  };
  using PsramBuffer = std::unique_ptr<uint8_t[], Free>;
  static PsramBuffer allocatePsram(const size_t bytes) {
    return PsramBuffer(fake::noMemory ? nullptr : static_cast<uint8_t*>(malloc(bytes)));
  }
};
