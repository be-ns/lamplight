#pragma once
// Host stand-in for the ESP32 Arduino core. Pins, time and tasks are backed by
// the simulated board (src/board.cpp, src/sched.cpp).
#include <sdkconfig.h>
#include <strings.h>

#include <algorithm>
#include <cassert>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iterator>
#include <utility>
#include <vector>

#include "Esp.h"
#include "HardwareSerial.h"
#include "Print.h"
#include "Stream.h"
#include "WString.h"
#include "driver/gpio.h"
#include "esp_arduino_version.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "pgmspace.h"

typedef uint8_t byte;
typedef bool boolean;
typedef unsigned int word;

#define HIGH 0x1
#define LOW 0x0
#define INPUT 0x01
#define OUTPUT 0x03
#define PULLUP 0x04
#define INPUT_PULLUP 0x05
#define PULLDOWN 0x08
#define INPUT_PULLDOWN 0x09
#define OPEN_DRAIN 0x10
#define OUTPUT_OPEN_DRAIN 0x13
#define DISABLED 0x00
#define RISING 0x01
#define FALLING 0x02
#define CHANGE 0x03
#define ONLOW 0x04
#define ONHIGH 0x05
#define LSBFIRST 0
#define MSBFIRST 1
#define PI 3.1415926535897932384626433832795

unsigned long millis();
unsigned long micros();
void delay(uint32_t ms);
void delayMicroseconds(uint32_t us);
void yield();

void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t level);
int digitalRead(uint8_t pin);
uint16_t analogRead(uint8_t pin);
uint32_t analogReadMilliVolts(uint8_t pin);
inline void analogReadResolution(uint8_t) {}
inline void analogSetAttenuation(int) {}
inline void analogSetPinAttenuation(uint8_t, int) {}
#define ADC_11db 3
void attachInterrupt(uint8_t pin, void (*isr)(), int mode);
void attachInterruptArg(uint8_t pin, void (*isr)(void*), void* arg, int mode);
void detachInterrupt(uint8_t pin);
#define digitalPinToInterrupt(p) (p)

bool ledcAttach(uint8_t pin, uint32_t hz, uint8_t bits);
bool ledcWrite(uint8_t pin, uint32_t duty);
uint32_t ledcChangeFrequency(uint8_t pin, uint32_t hz, uint8_t bits);
bool ledcDetach(uint8_t pin);
uint32_t ledcRead(uint8_t pin);

long random(long howBig);
long random(long low, long high);
void randomSeed(unsigned long seed);
inline long map(long x, long inMin, long inMax, long outMin, long outMax) {
  return (x - inMin) * (outMax - outMin) / (inMax - inMin) + outMin;
}

uint32_t getCpuFrequencyMhz();
bool setCpuFrequencyMhz(uint32_t mhz);
uint32_t getApbFrequency();
inline float temperatureRead() { return 25.0f; }
inline bool psramFound() { return true; }
void* ps_malloc(size_t n);
void* ps_calloc(size_t n, size_t size);
void* ps_realloc(void* p, size_t n);

void configTime(long gmtOffset, int dstOffset, const char* s1, const char* s2 = nullptr, const char* s3 = nullptr);
void configTzTime(const char* tz, const char* s1, const char* s2 = nullptr, const char* s3 = nullptr);
bool getLocalTime(struct tm* out, uint32_t timeoutMs = 5000);

inline bool isDigit(int c) { return isdigit(c) != 0; }
inline bool isSpace(int c) { return isspace(c) != 0; }

#define constrain(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))
#define bitRead(v, b) (((v) >> (b)) & 0x01)
#define bitSet(v, b) ((v) |= (1UL << (b)))
#define bitClear(v, b) ((v) &= ~(1UL << (b)))

using std::abs;
using std::isinf;
using std::isnan;
using std::max;
using std::min;
using std::round;

void setup();
void loop();

// Task stacks are the host's.
#define SET_LOOP_TASK_STACK_SIZE(bytes) static_assert((bytes) > 0);

// The Arduino variant's default SPI pins.
static constexpr uint8_t SS = 10, MOSI = 11, MISO = 13, SCK = 12;
