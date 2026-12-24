// Pins, the display's SPI bus, the I2C bus and the frontlight PWM.
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>

#include "sim.h"

SPIClass SPI;
TwoWire Wire(0);
TwoWire Wire1(1);

namespace sim {
namespace {
struct Pin {
  uint8_t mode = INPUT;
  uint8_t out = 0;
  bool held = false;
  bool pressed = false;  // buttons pull their pin low
  void (*isr)(void*) = nullptr;
  void* isrArg = nullptr;
  int isrMode = 0;
};
Pin pins[64];

struct Channel {
  bool attached = false;
  uint32_t hz = 0;
  uint8_t bits = 0;
  uint32_t duty = 0;
};
Channel light[2];
bool lightDirty = false;

Channel* channelOf(uint8_t pin) {
  return pin == PIN_LIGHT_COOL ? &light[0] : pin == PIN_LIGHT_WARM ? &light[1] : nullptr;
}
uint64_t lightChangedUs = 0;
void lightChanged() {
  lightChangedUs = nowUs();
  if (lightDirty) return;
  lightDirty = true;
  at(nowUs(), flushLight);  // the two channels change together: one event
}
void callPlain(void* fn) { reinterpret_cast<void (*)()>(fn)(); }
}  // namespace

uint64_t lightLastActivityUs() { return lightChangedUs; }

void flushLight() {
  if (!lightDirty) return;
  lightDirty = false;
  event("light", "\"hz\":%u,\"bits\":%u,\"cool\":%u,\"warm\":%u", light[0].hz, light[0].bits, light[0].duty,
        light[1].duty);
}

void inputLevelChanged(int pin, int level) {
  const Pin& p = pins[pin];
  if (!p.isr) return;
  if (p.isrMode == CHANGE || (p.isrMode == RISING && level) || (p.isrMode == FALLING && !level)) p.isr(p.isrArg);
}

void setButton(int pin, bool pressed) {
  if (pins[pin].pressed == pressed) return;
  pins[pin].pressed = pressed;
  inputLevelChanged(pin, pressed ? 0 : 1);
}

int outputLevel(int pin) { return pins[pin].out; }

}  // namespace sim

using namespace sim;

void pinMode(uint8_t pin, uint8_t mode) { pins[pin].mode = mode; }

void digitalWrite(uint8_t pin, uint8_t level) {
  Pin& p = pins[pin];
  if (p.held) return;
  const bool rising = !p.out && level;
  p.out = level ? 1 : 0;
  if (pin == PIN_EPD_RST && rising) panelReset();
}

int digitalRead(uint8_t pin) {
  tick(1);
  const Pin& p = pins[pin];
  if (p.mode == OUTPUT) return p.out;
  switch (pin) {
    case PIN_EPD_BUSY:
      return panelBusyLevel();
    case PIN_TOUCH_INT:
      return touchInterruptLevel();
    case PIN_UP:
    case PIN_DOWN:
    case PIN_POWER:
      return p.pressed ? 0 : 1;
    default:
      return (p.mode & PULLUP) ? 1 : 0;
  }
}
uint16_t analogRead(uint8_t) { return 0; }
uint32_t analogReadMilliVolts(uint8_t) { return 0; }

void attachInterruptArg(uint8_t pin, void (*isr)(void*), void* arg, int mode) {
  pins[pin].isr = isr;
  pins[pin].isrArg = arg;
  pins[pin].isrMode = mode;
}
void attachInterrupt(uint8_t pin, void (*isr)(), int mode) {
  attachInterruptArg(pin, callPlain, reinterpret_cast<void*>(isr), mode);
}
void detachInterrupt(uint8_t pin) { pins[pin].isr = nullptr; }

esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level) {
  digitalWrite(static_cast<uint8_t>(pin), level ? HIGH : LOW);
  return ESP_OK;
}
int gpio_get_level(gpio_num_t pin) { return digitalRead(static_cast<uint8_t>(pin)); }
esp_err_t gpio_set_direction(gpio_num_t pin, gpio_mode_t mode) {
  pinMode(static_cast<uint8_t>(pin), mode == GPIO_MODE_OUTPUT ? OUTPUT : INPUT);
  return ESP_OK;
}
esp_err_t gpio_config(const gpio_config_t* c) {
  for (int pin = 0; pin < 64; ++pin) {
    if ((c->pin_bit_mask >> pin) & 1)
      pinMode(static_cast<uint8_t>(pin), c->mode == GPIO_MODE_OUTPUT ? OUTPUT : c->pull_up_en ? INPUT_PULLUP : INPUT);
  }
  return ESP_OK;
}
esp_err_t gpio_hold_en(gpio_num_t pin) {
  pins[pin].held = true;
  return ESP_OK;
}
esp_err_t gpio_hold_dis(gpio_num_t pin) {
  pins[pin].held = false;
  return ESP_OK;
}
esp_err_t gpio_wakeup_enable(gpio_num_t, gpio_int_type_t) { return ESP_OK; }
esp_err_t gpio_wakeup_disable(gpio_num_t) { return ESP_OK; }

// --- Frontlight ----------------------------------------------------------------

bool ledcAttach(uint8_t pin, uint32_t hz, uint8_t bits) {
  Channel* c = channelOf(pin);
  if (!c) return false;
  *c = {true, hz, bits, 0};
  lightChanged();
  return true;
}
bool ledcWrite(uint8_t pin, uint32_t duty) {
  Channel* c = channelOf(pin);
  if (!c || !c->attached) return false;
  if (c->duty == duty) return true;
  c->duty = duty;
  lightChanged();
  return true;
}
uint32_t ledcRead(uint8_t pin) {
  const Channel* c = channelOf(pin);
  return c ? c->duty : 0;
}
uint32_t ledcChangeFrequency(uint8_t pin, uint32_t hz, uint8_t bits) {
  Channel* c = channelOf(pin);
  if (!c || !c->attached) return 0;
  if (c->hz == hz && c->bits == bits) return hz;
  c->hz = hz;
  c->bits = bits;
  lightChanged();
  return hz;
}
bool ledcDetach(uint8_t pin) {
  Channel* c = channelOf(pin);
  if (!c) return false;
  if (c->duty) lightChanged();
  *c = {};
  return true;
}

// --- SPI: only the display hangs on it -------------------------------------------

uint8_t SPIClass::transfer(uint8_t v) {
  if (outputLevel(PIN_EPD_CS) == 0) panelByte(outputLevel(PIN_EPD_DC) != 0, v);
  return 0xFF;
}
uint16_t SPIClass::transfer16(uint16_t v) {
  transfer(static_cast<uint8_t>(v >> 8));
  transfer(static_cast<uint8_t>(v));
  return 0xFFFF;
}
void SPIClass::writeBytes(const uint8_t* data, uint32_t n) {
  for (uint32_t i = 0; i < n; ++i) transfer(data[i]);
}
void SPIClass::transfer(void* data, uint32_t n) { writeBytes(static_cast<const uint8_t*>(data), n); }
void SPIClass::transferBytes(const uint8_t* data, uint8_t* out, uint32_t n) {
  if (data) writeBytes(data, n);
  if (out) memset(out, 0xFF, n);
}

// --- I2C ---------------------------------------------------------------------------

void TwoWire::beginTransmission(uint8_t a) {
  address = a;
  out.clear();
}
uint8_t TwoWire::endTransmission(bool) {
  const bool ok = bus == 0 && i2cWrite(address, out.data(), out.size());
  out.clear();
  return ok ? 0 : 2;
}
size_t TwoWire::requestFrom(uint8_t a, size_t n, bool) {
  in.assign(n, 0);
  inAt = 0;
  if (bus != 0 || !i2cRead(a, in.data(), n)) in.clear();
  return in.size();
}
size_t TwoWire::write(uint8_t v) {
  out.push_back(v);
  return 1;
}
size_t TwoWire::write(const uint8_t* data, size_t n) {
  out.insert(out.end(), data, data + n);
  return n;
}
int TwoWire::available() { return static_cast<int>(in.size() - inAt); }
int TwoWire::read() { return inAt < in.size() ? in[inAt++] : -1; }
int TwoWire::peek() { return inAt < in.size() ? in[inAt] : -1; }
