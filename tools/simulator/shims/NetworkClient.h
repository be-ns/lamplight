#pragma once
#include "Client.h"
// There is no network: nothing ever connects.
class NetworkClient : public Client {
 public:
  int connect(IPAddress, uint16_t) override { return 0; }
  int connect(const char*, uint16_t) override { return 0; }
  int connect(IPAddress, uint16_t, int32_t) { return 0; }
  int connect(const char*, uint16_t, int32_t) { return 0; }
  size_t write(uint8_t) override { return 0; }
  size_t write(const uint8_t*, size_t) override { return 0; }
  size_t write(Stream&) { return 0; }
  using Print::write;
  int available() override { return 0; }
  int read() override { return -1; }
  int read(uint8_t*, size_t) override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
  void clear() {}
  void stop() override {}
  uint8_t connected() override { return 0; }
  operator bool() override { return false; }
  int fd() const { return -1; }
  int setNoDelay(bool) { return 0; }
  int setSocketOption(int, int, const void*, size_t) { return -1; }
  void setConnectionTimeout(uint32_t) {}
  IPAddress remoteIP() const { return {}; }
  uint16_t remotePort() const { return 0; }
  IPAddress localIP() const { return {}; }
};
