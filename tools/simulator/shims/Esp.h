#pragma once
#include <cstdint>

class EspClass {
 public:
  uint32_t getFreeHeap();
  uint32_t getHeapSize();
  uint32_t getMinFreeHeap();
  uint32_t getMaxAllocHeap();
  uint32_t getFreePsram();
  uint32_t getPsramSize();
  uint32_t getMinFreePsram();
  uint32_t getMaxAllocPsram();
  [[noreturn]] void restart();
  uint32_t getCpuFreqMHz() { return 240; }
  uint32_t getFlashChipSize() { return 16u * 1024 * 1024; }
  uint32_t getFreeSketchSpace() { return 0x640000; }
  uint32_t getSketchSize() { return 0x500000; }
  const char* getChipModel() { return "ESP32-S3"; }
  uint8_t getChipRevision() { return 0; }
  const char* getSdkVersion() { return "simulator"; }
  uint64_t getEfuseMac();
};
extern EspClass ESP;
