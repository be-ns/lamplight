// lampsim: runs the Lamplight firmware as an Xteink X4 Pro without the X4 Pro.
//
// Each boot is its own child process, so a restart starts from clean memory just
// as on the device. What survives a restart lives in the shared Machine.
#include <Arduino.h>
#include <esp_random.h>
#include <esp_sleep.h>
#include <execinfo.h>
#include <malloc.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/personality.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include "sim.h"

extern "C" {
// The sections RTC_NOINIT_ATTR and RTC_DATA_ATTR fill; the linker names them.
extern char __start_rtc_noinit[] __attribute__((weak));
extern char __stop_rtc_noinit[] __attribute__((weak));
extern char __start_rtc_data[] __attribute__((weak));
extern char __stop_rtc_data[] __attribute__((weak));

// The firmware wraps these two to record a crash, then calls the originals.
void __real_panic_abort(const char*) { sim::endBoot(sim::Exit::Panic); }
void __real_panic_print_backtrace(const void*, int) {}

const char* __asan_default_options() {
  return "detect_leaks=0:abort_on_error=0:exitcode=99:detect_stack_use_after_return=0";
}
const char* __ubsan_default_options() { return "print_stacktrace=1"; }
}

namespace sim {
static Machine beforeMain;  // static constructors may ask for the time
Machine* machine = &beforeMain;
std::string outDirectory;

namespace {
constexpr uint64_t ROM_BOOT_US = 300000;  // boot loader, before setup()
constexpr int HANG_SECONDS = 60;

size_t noinitSize() { return static_cast<size_t>(__stop_rtc_noinit - __start_rtc_noinit); }
size_t dataSize() { return static_cast<size_t>(__stop_rtc_data - __start_rtc_data); }

void loopTask(void*) {
  setup();
  for (;;) {
    loop();
    vTaskDelay(0);
  }
}

void printTrace(const char* note) {
  if (write(2, note, strlen(note)) < 0) return;
  void* frames[64];
  backtrace_symbols_fd(frames, backtrace(frames, 64), 2);
}

// Runs every minute of host time: virtual time and the script must have moved.
void onAlarm(int) {
  static uint64_t lastTime = 0;
  static uint32_t lastLine = 0;
  if (machine->nowUs != lastTime || machine->line != lastLine) {
    lastTime = machine->nowUs;
    lastLine = machine->line;
    return;
  }
  printTrace("lampsim: the firmware is stuck in a loop here:\n");
  _exit(static_cast<int>(Exit::Hung));
}

[[maybe_unused]] void onCrash(int signal) {
  printTrace("lampsim: the firmware crashed here:\n");
  ::signal(signal, SIG_DFL);
  raise(signal);
}

void installHandlers() {
  static char stackMemory[256 * 1024];
  const stack_t stack{stackMemory, 0, sizeof(stackMemory)};
  sigaltstack(&stack, nullptr);
  struct sigaction action{};
  action.sa_flags = SA_ONSTACK | SA_RESTART;
  action.sa_handler = onAlarm;
  sigaction(SIGALRM, &action, nullptr);
#if !defined(__SANITIZE_ADDRESS__)  // the sanitizer prints a better trace
  action.sa_flags = SA_ONSTACK | SA_NODEFER;
  action.sa_handler = onCrash;
  for (const int s : {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT}) sigaction(s, &action, nullptr);
#endif
  const itimerval every{{HANG_SECONDS, 0}, {HANG_SECONDS, 0}};
  setitimer(ITIMER_REAL, &every, nullptr);
}

[[noreturn]] void boot() {
  machine->nowUs += ROM_BOOT_US;
  machine->bootUs = machine->nowUs;
  ++machine->boots;
  if (noinitSize()) memcpy(__start_rtc_noinit, machine->rtcNoinit, noinitSize());
  if (dataSize() && machine->resetReason == ESP_RST_DEEPSLEEP) memcpy(__start_rtc_data, machine->rtcData, dataSize());
  nvsLoad(outDirectory + "/nvs.txt");
  if (!cardOpen(outDirectory + "/card.img", false)) _exit(1);

  static const char* const reasons[] = {"unknown", "power_on", "external", "software", "panic"};
  event("boot", "\"reason\":\"%s\"",
        machine->resetReason == ESP_RST_DEEPSLEEP ? "wake" : reasons[std::min(machine->resetReason, 4)]);
  if (machine->powerHeldUntilUs > machine->nowUs) {
    setButton(PIN_POWER, true);
    setButton(PIN_DOWN, machine->downHeld);
    at(machine->powerHeldUntilUs, [] {
      setButton(PIN_POWER, false);
      setButton(PIN_DOWN, false);
    });
  }

  installHandlers();
  spawn(loopTask, nullptr, "loopTask", 1);
  spawn(scriptTask, nullptr, "script", 99);
  runScheduler();
  abort();
}

int usage() {
  fprintf(stderr,
          "usage: lampsim --card DIR --script FILE [--out DIR] [--first-boot-time EPOCH] [--continue]\n"
          "See tools/simulator/README.md.\n");
  return 2;
}

// The battery was out. RTC memory and the panel's own come up as noise; the ink
// stays, and so does the clock.
void powerOn() {
  for (uint8_t& b : machine->rtcNoinit) b = static_cast<uint8_t>(esp_random());
  memset(machine->panel.ram, 0xA5, sizeof(machine->panel.ram));
  machine->resetReason = ESP_RST_POWERON;
  machine->wakeCause = ESP_SLEEP_WAKEUP_UNDEFINED;
  machine->powerHeldUntilUs = machine->nowUs + ROM_BOOT_US + 1000000;  // the press that switched it on
}

bool saveState(const std::string& path) {
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = fwrite(machine, sizeof(Machine), 1, f) == 1;
  return fclose(f) == 0 && ok;
}
bool loadState(const std::string& path) {
  FILE* f = fopen(path.c_str(), "rb");
  if (!f) return false;
  const bool ok = fread(machine, sizeof(Machine), 1, f) == 1;
  fclose(f);
  return ok;
}

}  // namespace

void endBoot(Exit how) {
  panelSettle();
  if (how != Exit::ScriptDone) {  // the PWM stops with the chip
    ledcDetach(PIN_LIGHT_COOL);
    ledcDetach(PIN_LIGHT_WARM);
  }
  flushLight();
  if (noinitSize()) memcpy(machine->rtcNoinit, __start_rtc_noinit, noinitSize());
  if (dataSize()) memcpy(machine->rtcData, __start_rtc_data, dataSize());
  if (how == Exit::DeepSleep) event("sleep");
  _exit(static_cast<int>(how));
}

static int run(int argc, char** argv) {
  std::string card, script, out = "lampsim-out";
  int64_t firstBootTime = 0;
  bool haveTime = false, resume = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    const bool more = i + 1 < argc;
    if (a == "--card" && more)
      card = argv[++i];
    else if (a == "--script" && more)
      script = argv[++i];
    else if (a == "--out" && more)
      out = argv[++i];
    else if (a == "--first-boot-time" && more)
      firstBootTime = strtoll(argv[++i], nullptr, 10), haveTime = true;
    else if (a == "--continue")
      resume = true;
    else
      return usage();
  }
  if (script.empty() || (card.empty() && !resume)) return usage();
  if (!loadScript(script)) return 2;
  struct stat st{};
  if (!resume && (stat(card.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))) {
    fprintf(stderr, "lampsim: no folder %s to make the card from\n", card.c_str());
    return 2;
  }
  if (noinitSize() > RTC_MEMORY_MAX || dataSize() > RTC_MEMORY_MAX) {
    fprintf(stderr, "lampsim: the firmware keeps more RTC memory than the simulator has room for\n");
    return 1;
  }

  while (out.size() > 1 && out.back() == '/') out.pop_back();
  if (mkdir(out.c_str(), 0777) != 0 && errno != EEXIST) {
    fprintf(stderr, "lampsim: cannot make %s\n", out.c_str());
    return 1;
  }
  outDirectory = out;
  void* shared = mmap(nullptr, sizeof(Machine), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
  if (shared == MAP_FAILED) return 1;
  machine = static_cast<Machine*>(shared);

  const std::string statePath = out + "/state.bin", imagePath = out + "/card.img";
  openLogs(out, resume);
  if (resume) {
    if (!loadState(statePath)) {
      fprintf(stderr, "lampsim: nothing to continue in %s\n", out.c_str());
      return 2;
    }
    machine->line = 0;
    machine->lineActed = false;
    machine->failures = 0;
    if (!cardOpen(imagePath, false)) return 1;
  } else {
    remove((out + "/nvs.txt").c_str());
    if (!cardOpen(imagePath, true) || !cardImport(card)) {
      fprintf(stderr, "lampsim: cannot build the card from %s\n", card.c_str());
      return 1;
    }
    machine->nowUs = 0;
    machine->randomState = 0x9E3779B97F4A7C15ull;
    memset(machine->panel.glass, 0xFF, sizeof(machine->panel.glass));
    machine->batteryPercent = 80;
    machine->rtcValid = haveTime;
    machine->rtcBaseUs = firstBootTime * 1000000;
  }

  if (!machine->asleep) powerOn();

  uint32_t bootsOnLine = 0, line = 0;
  int result = 0;
  if (machine->asleep) {
    machine->asleep = false;
    machine->resetReason = ESP_RST_DEEPSLEEP;
    machine->wakeCause = ESP_SLEEP_WAKEUP_EXT1;
    if (!scriptWhileAsleep()) {
      machine->asleep = true;
      saveState(statePath);
      return machine->failures ? 1 : 0;
    }
  }
  for (;;) {
    bootsOnLine = machine->line == line ? bootsOnLine + 1 : 0;
    line = machine->line;
    if (bootsOnLine > 8) {
      fail("the firmware keeps restarting");
      result = 1;
      break;
    }
    fflush(nullptr);
    const pid_t child = fork();
    if (child == 0) boot();
    if (child < 0) return 1;
    int status = 0;
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
    }
    const int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    machine->wakeCause = ESP_SLEEP_WAKEUP_UNDEFINED;
    machine->powerHeldUntilUs = 0;
    machine->downHeld = false;
    if (code == static_cast<int>(Exit::ScriptDone)) break;
    if (code == static_cast<int>(Exit::Restart)) {
      machine->resetReason = ESP_RST_SW;
    } else if (code == static_cast<int>(Exit::Panic)) {
      machine->resetReason = ESP_RST_PANIC;
    } else if (code == static_cast<int>(Exit::DeepSleep)) {
      machine->resetReason = ESP_RST_DEEPSLEEP;
      machine->wakeCause = ESP_SLEEP_WAKEUP_EXT1;
      if (!scriptWhileAsleep()) {
        machine->asleep = true;
        break;
      }
    } else {
      if (code == static_cast<int>(Exit::Hung))
        fail("the firmware hung");
      else if (WIFSIGNALED(status))
        fail(std::string("the firmware died here: ") + strsignal(WTERMSIG(status)));
      else
        fail("the firmware died here, see the messages above");
      result = 1;
      break;
    }
  }
  if (!saveState(statePath)) result = 1;
  if (!card.empty() && !cardExportChanges(card, out + "/card-changes")) result = 1;
  return machine->failures ? 1 : result;
}

}  // namespace sim

int main(int argc, char** argv) {
  // Fixed addresses and a fixed environment, so that no run differs from another.
  const int persona = personality(0xffffffff);
  if (persona != -1 && !(persona & ADDR_NO_RANDOMIZE) && personality(persona | ADDR_NO_RANDOMIZE) != -1) {
    char tz[] = "TZ=UTC0", locale[] = "LC_ALL=C";
    char* environment[] = {tz, locale, nullptr};
    execve("/proc/self/exe", argv, environment);
  }
  setenv("TZ", "UTC0", 1);
  tzset();
#if !defined(__SANITIZE_ADDRESS__)
  mallopt(M_PERTURB, 0x5A);
#endif
  const int result = sim::run(argc, argv);
  fflush(nullptr);
  _exit(result);  // the firmware's globals are not made to be destroyed
}
