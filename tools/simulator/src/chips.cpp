// The three chips on the I2C bus: GT911 touch, BM8563 clock, CW2017 battery gauge.
#include <cstring>
#include <ctime>

#include "sim.h"

namespace sim {
namespace {

constexpr uint8_t TOUCH = 0x5D, CLOCK = 0x51, GAUGE = 0x63;
constexpr int PIN_TOUCH_POWER = 2;  // low = on
constexpr uint64_t TOUCH_FRAME_US = 10000;

// --- GT911 ---
struct {
  bool down = false, key = false;
  int x = 0, y = 0;
  bool scanning = false;
  bool owed = false;  // something changed that no frame has reported yet
  uint8_t status = 0;
  uint8_t point[8] = {};
  uint16_t reg = 0;
  bool intLow = false;
} touch;

void touchFrame() {
  // The chip keeps an unread frame until the host clears the status register.
  if (touch.status == 0 && (touch.down || touch.owed)) {
    touch.owed = false;
    touch.status = static_cast<uint8_t>(0x80 | (touch.key ? 0x10 : 0) | (touch.down ? 1 : 0));
    if (touch.down) {
      const uint8_t p[8] = {static_cast<uint8_t>(touch.x),
                            static_cast<uint8_t>(touch.x >> 8),
                            static_cast<uint8_t>(touch.y),
                            static_cast<uint8_t>(touch.y >> 8),
                            40,
                            0,
                            0,
                            0};
      memcpy(touch.point, p, sizeof(p));
    }
    touch.intLow = true;
    inputLevelChanged(PIN_TOUCH_INT, 0);
    at(nowUs() + 1000, [] {
      touch.intLow = false;
      inputLevelChanged(PIN_TOUCH_INT, 1);
    });
  }
  touch.scanning = touch.down || touch.owed;
  if (touch.scanning) at(nowUs() + TOUCH_FRAME_US, touchFrame);
}

void touchChanged() {
  touch.owed = true;
  if (touch.scanning) return;
  touch.scanning = true;
  at(nowUs(), touchFrame);
}

// --- BM8563 ---
uint8_t clockReg = 0;
uint8_t clockControl[2] = {};

uint8_t bcd(int v) { return static_cast<uint8_t>(((v / 10) << 4) | (v % 10)); }
int fromBcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }

uint8_t clockRead(uint8_t reg) {
  if (reg < 2) return clockControl[reg];
  if (reg > 8) return 0;
  const time_t t = static_cast<time_t>(rtcChipSeconds());
  tm d{};
  gmtime_r(&t, &d);
  switch (reg) {
    case 2:
      return static_cast<uint8_t>(bcd(d.tm_sec) | (machine->rtcValid ? 0 : 0x80));  // top bit: power was lost
    case 3:
      return bcd(d.tm_min);
    case 4:
      return bcd(d.tm_hour);
    case 5:
      return bcd(d.tm_mday);
    case 6:
      return static_cast<uint8_t>(d.tm_wday);
    case 7:
      return static_cast<uint8_t>(bcd(d.tm_mon + 1) | (d.tm_year < 100 ? 0x80 : 0));
    default:
      return bcd(d.tm_year % 100);
  }
}

void clockWrite(uint8_t reg, const uint8_t* v, size_t n) {
  if (reg == 2 && n >= 7) {
    tm d{};
    d.tm_sec = fromBcd(v[0] & 0x7F);
    d.tm_min = fromBcd(v[1] & 0x7F);
    d.tm_hour = fromBcd(v[2] & 0x3F);
    d.tm_mday = fromBcd(v[3] & 0x3F);
    d.tm_mon = fromBcd(v[5] & 0x1F) - 1;
    d.tm_year = fromBcd(v[6]) + ((v[5] & 0x80) ? 0 : 100);
    machine->rtcBaseUs = static_cast<int64_t>(timegm(&d)) * 1000000 - static_cast<int64_t>(nowUs());
    machine->rtcValid = (v[0] & 0x80) == 0;
    event("clock_set", "\"epoch\":%lld", static_cast<long long>(rtcChipSeconds()));
    return;
  }
  for (size_t i = 0; i < n && reg + i < 2; ++i) clockControl[reg + i] = v[i];
}

// --- CW2017 ---
uint8_t gaugeReg = 0;

uint8_t gaugeRead(uint8_t reg) {
  switch (reg) {
    case 0x00:
      return 0x0F;  // running
    case 0x02:
      return 0x31;  // 3.95 V in steps of 312.5 uV
    case 0x03:
      return 0x60;
    case 0x04:
      return (machine->gauge[0x0B] & 0x80) ? machine->batteryPercent : 0;  // no battery profile, no reading
    default:
      return reg < sizeof(machine->gauge) ? machine->gauge[reg] : 0;
  }
}

}  // namespace

void touchSet(bool down, int x, int y) {
  const bool changed = down != touch.down || x != touch.x || y != touch.y;
  touch.down = down;
  touch.x = x;
  touch.y = y;
  if (changed) touchChanged();
}

void homeKeySet(bool down) {
  if (touch.key == down) return;
  touch.key = down;
  touchChanged();
}

int touchInterruptLevel() { return touch.intLow ? 0 : 1; }

int64_t rtcChipSeconds() { return (machine->rtcBaseUs + static_cast<int64_t>(nowUs())) / 1000000; }

bool i2cWrite(uint8_t address, const uint8_t* data, size_t n) {
  if (address == TOUCH && outputLevel(PIN_TOUCH_POWER) == 0) {
    if (n >= 2) touch.reg = static_cast<uint16_t>((data[0] << 8) | data[1]);
    if (n >= 3 && touch.reg == 0x814E && data[2] == 0) touch.status = 0;
    return true;
  }
  if (address == CLOCK) {
    if (n) clockReg = data[0];
    if (n > 1) clockWrite(clockReg, data + 1, n - 1);
    return true;
  }
  if (address == GAUGE) {
    if (n) gaugeReg = data[0];
    for (size_t i = 1; i < n && gaugeReg + i - 1 < sizeof(machine->gauge); ++i)
      machine->gauge[gaugeReg + i - 1] = data[i];
    return true;
  }
  return false;
}

bool i2cRead(uint8_t address, uint8_t* out, size_t n) {
  tick(static_cast<uint32_t>(n * 25));  // 9 clocks a byte at 400 kHz
  if (address == TOUCH && outputLevel(PIN_TOUCH_POWER) == 0) {
    for (size_t i = 0; i < n; ++i) {
      const unsigned reg = touch.reg + i;
      out[i] = reg == 0x814E ? touch.status : reg >= 0x8150 && reg < 0x8158 ? touch.point[reg - 0x8150] : 0;
    }
    return true;
  }
  if (address == CLOCK) {
    for (size_t i = 0; i < n; ++i) out[i] = clockRead(static_cast<uint8_t>(clockReg + i));
    return true;
  }
  if (address == GAUGE) {
    for (size_t i = 0; i < n; ++i) out[i] = gaugeRead(static_cast<uint8_t>(gaugeReg + i));
    return true;
  }
  return false;
}

}  // namespace sim
