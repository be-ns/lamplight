// events.jsonl, serial.log and the serial port itself.
#include <Arduino.h>
#include <fcntl.h>
#include <unistd.h>

#include <deque>

#include "sim.h"

HWCDC Serial;

namespace sim {
namespace {
int eventsFd = -1, serialFd = -1;
std::string serialLine;
std::deque<uint8_t> input;

void writeAll(int fd, const char* data, size_t n) {
  while (n) {
    const ssize_t did = write(fd, data, n);
    if (did <= 0) return;
    data += did;
    n -= static_cast<size_t>(did);
  }
}
}  // namespace

void openLogs(const std::string& directory, bool append) {
  const int flags = O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC | (append ? 0 : O_TRUNC);
  eventsFd = open((directory + "/events.jsonl").c_str(), flags, 0666);
  serialFd = open((directory + "/serial.log").c_str(), flags, 0666);
}

std::string jsonString(const std::string& s) {
  std::string out = "\"";
  for (const char c : s) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (static_cast<unsigned char>(c) < 0x20) {
      char code[8];
      snprintf(code, sizeof(code), "\\u%04x", c);
      out += code;
    } else {
      out += c;
    }
  }
  return out + "\"";
}

void event(const char* type, const char* fieldsFormat, ...) {
  char fields[2048] = "";
  if (fieldsFormat) {
    va_list args;
    va_start(args, fieldsFormat);
    vsnprintf(fields, sizeof(fields), fieldsFormat, args);
    va_end(args);
  }
  char line[2300];
  const int n = snprintf(line, sizeof(line), "{\"t\":%llu,\"boot\":%u,\"type\":\"%s\"%s%s}\n",
                         static_cast<unsigned long long>(nowMs()), machine->boots, type, fields[0] ? "," : "", fields);
  writeAll(eventsFd, line, std::min<size_t>(n, sizeof(line) - 1));
}

void fail(const std::string& what) {
  ++machine->failures;
  event("error", "\"note\":%s", jsonString(what).c_str());
  fprintf(stderr, "lampsim: %s\n", what.c_str());
}

void serialOutput(const uint8_t* data, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    if (data[i] == '\r') continue;
    if (data[i] != '\n') {
      serialLine += static_cast<char>(data[i]);
      if (serialLine.size() < 4000) continue;
    }
    if (serialLine.find("[ERR]") != std::string::npos)
      event("log_error", "\"line\":%s", jsonString(serialLine.substr(0, 900)).c_str());
    serialLine += '\n';
    writeAll(serialFd, serialLine.data(), serialLine.size());
    serialLine.clear();
  }
}

void serialInput(const std::string& line) {
  input.insert(input.end(), line.begin(), line.end());
  input.push_back('\n');
}

}  // namespace sim

void HWCDC::end() {}
int HWCDC::available() { return static_cast<int>(sim::input.size()); }
int HWCDC::read() {
  if (sim::input.empty()) return -1;
  const uint8_t c = sim::input.front();
  sim::input.pop_front();
  return c;
}
int HWCDC::peek() { return sim::input.empty() ? -1 : sim::input.front(); }
size_t HWCDC::write(const uint8_t* data, size_t n) {
  sim::serialOutput(data, n);
  return n;
}
