#pragma once
// The one USB serial port. Output goes to serial.log; input comes from the
// script's `cmd` lines.
#include "Stream.h"

class HWCDC : public Stream {
 public:
  void begin(unsigned long = 0) {}
  void end();
  int available() override;
  int read() override;
  int peek() override;
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* data, size_t n) override;
  using Print::write;
  void flush() override {}
  int availableForWrite() override { return 256; }
  void setTxTimeoutMs(uint32_t) {}
  size_t setRxBufferSize(size_t n) { return n; }
  size_t setTxBufferSize(size_t n) { return n; }
  void setDebugOutput(bool) {}
  bool isPlugged() const { return true; }
  bool isConnected() const { return true; }
  operator bool() const { return true; }
};
using HardwareSerial = HWCDC;
extern HWCDC Serial;
