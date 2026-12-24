#pragma once
#include <Arduino.h>
class TwoWire : public Stream {
 public:
  explicit TwoWire(uint8_t bus) : bus(bus) {}
  bool begin(int = -1, int = -1, uint32_t = 0) { return true; }
  bool end() { return true; }
  bool setClock(uint32_t) { return true; }
  void setTimeOut(uint16_t) {}
  size_t setBufferSize(size_t n) { return n; }
  void beginTransmission(uint8_t address);
  uint8_t endTransmission(bool stop = true);
  size_t requestFrom(uint8_t address, size_t n, bool stop = true);
  size_t write(uint8_t v) override;
  size_t write(const uint8_t* data, size_t n) override;
  using Print::write;
  size_t write(int v) { return write(static_cast<uint8_t>(v)); }
  int available() override;
  int read() override;
  int peek() override;

 private:
  uint8_t bus;
  uint8_t address = 0;
  std::vector<uint8_t> out;
  std::vector<uint8_t> in;
  size_t inAt = 0;
};
extern TwoWire Wire;
extern TwoWire Wire1;
