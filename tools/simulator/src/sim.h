#pragma once
// Internals of the simulated X4 Pro. The firmware never includes this file.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

struct SimTask;

namespace sim {

constexpr int PORTRAIT_W = 480;
constexpr int PORTRAIT_H = 800;
constexpr int PANEL_W = 800;  // the controller scans the glass sideways
constexpr int PANEL_H = 480;
constexpr size_t PLANE_BYTES = PANEL_W / 8 * PANEL_H;
constexpr size_t RTC_MEMORY_MAX = 16 * 1024;
constexpr size_t SHOWN_TEXT_MAX = 128 * 1024;
constexpr uint64_t NEVER = UINT64_MAX;

// The display controller, plus the glass it drives.
struct Panel {
  uint8_t ram[2][PLANE_BYTES];      // [0] = 0x24 (BW), [1] = 0x26 (RED)
  uint8_t glass[PANEL_H][PANEL_W];  // what a reader sees, 0 black .. 255 white
  uint8_t lut[112];
  bool lutLoaded;  // a table came in over 0x32 since the last OTP load
  bool asleep;
  uint8_t command, args[8];
  uint32_t argCount;
  uint8_t entryMode, ctrl1a, ctrl2;
  uint16_t xStart, xEnd, yStart, yEnd, xCount, yCount;
  uint64_t busyUntilUs;
};

// Everything that outlives a reboot. It sits in memory shared between the
// parent process and the one child process per boot.
struct Machine {
  uint64_t nowUs;   // virtual time since the first power on
  uint64_t bootUs;  // when the current boot started
  uint32_t boots;
  int resetReason;  // esp_reset_reason_t
  int wakeCause;    // esp_sleep_wakeup_cause_t
  bool asleep;

  // Script progress.
  uint32_t line;
  bool lineActed;
  uint64_t lineUntilUs;
  uint64_t powerHeldUntilUs;  // Power pressed across a boot (wake)
  bool downHeld;              // the Down key with it (wake down)
  uint32_t failures;

  // Clock chip (BM8563): seconds since 1970 = rtcBase + now.
  int64_t rtcBaseUs;
  bool rtcValid;
  // The ESP's own clock keeps running over resets and deep sleep.
  int64_t systemClockBaseUs;

  uint64_t randomState;
  uint8_t rtcNoinit[RTC_MEMORY_MAX];
  uint8_t rtcData[RTC_MEMORY_MAX];
  uint8_t gauge[0x60];  // battery gauge registers, powered by the cell itself
  uint8_t batteryPercent;

  Panel panel;
  char shownText[SHOWN_TEXT_MAX];  // the text on the glass, one JSON object a line
};
extern Machine* machine;

enum class Exit : int { ScriptDone = 0, DeepSleep = 40, Restart = 41, Panic = 42, Hung = 43 };
[[noreturn]] void endBoot(Exit how);

// --- sched.cpp ---
uint64_t nowUs();
inline uint64_t nowMs() { return nowUs() / 1000; }
void tick(uint32_t us);  // the current task spends time without blocking
void sleepUs(uint64_t us);
void sleepUntilUs(uint64_t t);
void at(uint64_t us, std::function<void()> fn);  // hardware event, runs like an interrupt
SimTask* spawn(void (*fn)(void*), void* arg, const char* name, unsigned prio);
void runScheduler();
bool inTask();  // false before the first boot, in the parent, and in interrupts

// --- board.cpp ---
constexpr int PIN_UP = 0, PIN_POWER = 3, PIN_DOWN = 7;
constexpr int PIN_TOUCH_INT = 10, PIN_EPD_BUSY = 6, PIN_EPD_DC = 18, PIN_EPD_CS = 13, PIN_EPD_RST = 14;
constexpr int PIN_LIGHT_COOL = 8, PIN_LIGHT_WARM = 9;
void setButton(int pin, bool pressed);
void inputLevelChanged(int pin, int level);  // fires attached interrupts
int outputLevel(int pin);
void flushLight();  // write out a pending frontlight event
uint64_t lightLastActivityUs();

// --- chips.cpp ---
void touchSet(bool down, int x, int y);  // portrait pixels
void homeKeySet(bool down);
int touchInterruptLevel();
bool i2cWrite(uint8_t address, const uint8_t* data, size_t n);  // false: nobody answered
bool i2cRead(uint8_t address, uint8_t* out, size_t n);
int64_t rtcChipSeconds();

// --- panel.cpp ---
void panelByte(bool isData, uint8_t value);
void panelReset();
int panelBusyLevel();
bool panelBusy();
uint64_t panelLastActivityUs();  // 0 until this boot has drawn something
void panelSettle();              // a refresh in flight finishes on its own when the ESP resets
bool writePng(const std::string& path);

// --- text.cpp ---
std::string drawnText();  // drawn since the frame was last cleared, one JSON object a line

// --- card.cpp ---
bool cardOpen(const std::string& image, bool fresh);
bool cardImport(const std::string& directory);
bool cardExportChanges(const std::string& original, const std::string& to);
uint64_t cardLastActivityUs();

// --- net / idf ---
void nvsLoad(const std::string& path);
void serialInput(const std::string& line);

// --- log.cpp ---
void openLogs(const std::string& directory, bool append);
void event(const char* type, const char* fieldsFormat = nullptr, ...) __attribute__((format(printf, 2, 3)));
void fail(const std::string& what);  // an error event, a message, and a non-zero exit at the end
std::string jsonString(const std::string& s);
void serialOutput(const uint8_t* data, size_t n);

// --- script.cpp ---
bool loadScript(const std::string& path);
void scriptTask(void*);
bool scriptWhileAsleep();  // false: the script has ended

extern std::string outDirectory;

}  // namespace sim
