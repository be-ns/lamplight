#pragma once
#include <Arduino.h>
#define SPI_MODE0 0
#define SPI_MODE1 1
#define SPI_MODE2 2
#define SPI_MODE3 3
#define FSPI 0
#define HSPI 1
class SPISettings {
 public:
  SPISettings() = default;
  SPISettings(uint32_t, uint8_t, uint8_t) {}
};
class SPIClass {
 public:
  explicit SPIClass(uint8_t = FSPI) {}
  bool begin(int8_t = -1, int8_t = -1, int8_t = -1, int8_t = -1) { return true; }
  void end() {}
  void beginTransaction(const SPISettings&) {}
  void endTransaction() {}
  uint8_t transfer(uint8_t v);
  uint16_t transfer16(uint16_t v);
  void transfer(void* data, uint32_t n);
  void transferBytes(const uint8_t* data, uint8_t* out, uint32_t n);
  void write(uint8_t v) { transfer(v); }
  void writeBytes(const uint8_t* data, uint32_t n);
  void setFrequency(uint32_t) {}
};
extern SPIClass SPI;
