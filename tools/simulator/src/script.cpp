// Runs the script: fingers, keys, waiting and screenshots.
#include <Arduino.h>
#include <esp_system.h>

#include <fstream>
#include <sstream>

#include "sim.h"

extern "C" void __wrap_panic_abort(const char* message);

namespace sim {
namespace {

struct Line {
  int number;
  std::string text, verb;
  std::vector<std::string> args;
};
std::vector<Line> script;

constexpr uint64_t MS = 1000;
constexpr uint64_t FINGER_STEP = 10 * MS;
constexpr uint64_t QUIET = 400 * MS;
constexpr uint64_t IDLE_LIMIT = 180'000 * MS;
constexpr uint64_t SLEEP_LIMIT = 60'000 * MS;

struct Verb {
  const char* name;
  size_t minArgs, maxArgs;
  bool textual;  // arguments are words, not numbers
};
constexpr Verb VERBS[] = {
    {"wait", 1, 1, false},    {"tap", 2, 2, false},  {"hold", 3, 3, false},      {"drag", 5, 5, false},
    {"drag2", 6, 6, false},   {"home", 0, 0, false}, {"home_hold", 0, 1, false}, {"key", 1, 2, true},
    {"cmd", 1, 99, true},     {"shot", 1, 1, true},  {"sleep", 0, 0, false},     {"wake", 0, 1, true},
    {"crash", 0, 0, false},   {"idle", 0, 0, false}, {"clock", 1, 1, false},     {"text", 1, 1, true},
    {"battery", 1, 1, false},
};

int number(const Line& l, size_t i, int fallback = 0) { return i < l.args.size() ? atoi(l.args[i].c_str()) : fallback; }

void nextLine() {
  ++machine->line;
  machine->lineActed = false;
  machine->lineUntilUs = 0;
}

void shot(const Line& l) {
  const std::string path = outDirectory + "/" + l.args[0] + ".png";
  if (!writePng(path)) fail("cannot write " + path);
  event("shot", "\"name\":%s", jsonString(l.args[0]).c_str());
}

void text(const Line& l) {
  const std::string path = outDirectory + "/" + l.args[0] + ".text.jsonl";
  FILE* f = fopen(path.c_str(), "wb");
  const bool ok = f && fputs(machine->shownText, f) >= 0;
  if (!f || fclose(f) != 0 || !ok) fail("cannot write " + path);
  event("text", "\"name\":%s", jsonString(l.args[0]).c_str());
}

void moveClock(const Line& l) {
  const int64_t by = strtoll(l.args[0].c_str(), nullptr, 10) * 1000000;
  machine->rtcBaseUs += by;
  machine->systemClockBaseUs += by;
}

void drag(int x1, int y1, int x2, int y2, int stillMs, int moveMs) {
  touchSet(true, x1, y1);
  if (stillMs > 0) sleepUs(stillMs * MS);
  const int steps = std::max<int>(1, static_cast<int>(moveMs * MS / FINGER_STEP));
  for (int i = 1; i <= steps; ++i) {
    sleepUs(FINGER_STEP);
    touchSet(true, x1 + (x2 - x1) * i / steps, y1 + (y2 - y1) * i / steps);
  }
  sleepUs(FINGER_STEP * 2);
  touchSet(false, x2, y2);
  sleepUs(50 * MS);
}

void pressPower(uint64_t us) {
  setButton(PIN_POWER, true);
  sleepUs(us);
  setButton(PIN_POWER, false);
}

void run(const Line& l) {
  const std::string& v = l.verb;
  if (v == "wait") {
    // The end is fixed once, so a reboot in the middle does not start it over.
    if (!machine->lineActed) machine->lineUntilUs = nowUs() + strtoull(l.args[0].c_str(), nullptr, 10) * MS;
    machine->lineActed = true;
    sleepUntilUs(machine->lineUntilUs);
  } else if (v == "tap" || v == "hold") {
    touchSet(true, number(l, 0), number(l, 1));
    sleepUs(number(l, 2, 60) * MS);
    touchSet(false, number(l, 0), number(l, 1));
    sleepUs(50 * MS);
  } else if (v == "drag") {
    drag(number(l, 0), number(l, 1), number(l, 2), number(l, 3), 0, number(l, 4));
  } else if (v == "drag2") {
    drag(number(l, 0), number(l, 1), number(l, 2), number(l, 3), number(l, 4), number(l, 5));
  } else if (v == "home" || v == "home_hold") {
    homeKeySet(true);
    sleepUs((v == "home" ? 80 : number(l, 0, 1200)) * MS);
    homeKeySet(false);
    sleepUs(50 * MS);
  } else if (v == "key") {
    const int pin = l.args[0] == "up" ? PIN_UP : l.args[0] == "down" ? PIN_DOWN : PIN_POWER;
    if (!machine->lineActed) {
      machine->lineActed = true;  // Power can end this boot
      setButton(pin, true);
      sleepUs(number(l, 1, 100) * MS);
      setButton(pin, false);
    }
    sleepUs(50 * MS);
  } else if (v == "cmd") {
    std::string text = l.text.substr(l.text.find("cmd") + 3);
    text.erase(0, text.find_first_not_of(" \t"));
    serialInput(text.rfind("CMD:", 0) == 0 ? text : "CMD:" + text);
    sleepUs(50 * MS);
  } else if (v == "shot") {
    shot(l);
  } else if (v == "text") {
    text(l);
  } else if (v == "idle") {
    const uint64_t start = nowUs();
    for (;;) {
      // Nothing on the panel yet means the firmware is still starting.
      // Night fades the light first and draws after.
      const uint64_t last = std::max({start, panelLastActivityUs(), cardLastActivityUs(), lightLastActivityUs()});
      if (panelLastActivityUs() && nowUs() >= last + QUIET) break;
      if (nowUs() >= start + IDLE_LIMIT) {
        fail("line " + std::to_string(l.number) + ": still drawing or reading after three minutes");
        break;
      }
      sleepUntilUs(std::max(nowUs() + FINGER_STEP, std::min(last + QUIET, start + IDLE_LIMIT)));
    }
  } else if (v == "sleep") {
    if (machine->lineActed) {  // a boot later: it slept and woke, or never slept
      if (machine->resetReason != ESP_RST_DEEPSLEEP)
        fail("line " + std::to_string(l.number) + ": the device restarted instead of going to sleep");
      return;
    }
    machine->lineActed = true;
    pressPower(1500 * MS);
    sleepUs(SLEEP_LIMIT);
    fail("line " + std::to_string(l.number) + ": the device did not go to sleep");
  } else if (v == "wake") {
    fail("line " + std::to_string(l.number) + ": wake, but the device is not asleep");
  } else if (v == "crash") {
    if (machine->lineActed) return;
    machine->lineActed = true;
    __wrap_panic_abort("crash asked for by the simulator script");
  } else if (v == "clock") {
    moveClock(l);
  } else if (v == "battery") {
    machine->batteryPercent = static_cast<uint8_t>(std::clamp(number(l, 0), 0, 100));
  }
}

}  // namespace

bool loadScript(const std::string& path) {
  std::ifstream in(path);
  if (!in) {
    fprintf(stderr, "lampsim: cannot read %s\n", path.c_str());
    return false;
  }
  bool ok = true;
  int number = 0;
  for (std::string text; std::getline(in, text);) {
    ++number;
    if (!text.empty() && text.back() == '\r') text.pop_back();
    std::istringstream words(text);
    Line l{number, text, "", {}};
    if (!(words >> l.verb) || l.verb[0] == '#') continue;
    for (std::string w; words >> w;) {
      if (w[0] == '#' && l.verb != "cmd") break;
      l.args.push_back(w);
    }
    const Verb* verb = nullptr;
    for (const Verb& v : VERBS) {
      if (l.verb == v.name) verb = &v;
    }
    std::string wrong;
    if (!verb) {
      wrong = "unknown command";
    } else if (l.args.size() < verb->minArgs || l.args.size() > verb->maxArgs) {
      wrong = "wrong number of arguments";
    } else if (!verb->textual) {
      for (const std::string& a : l.args) {
        char* end;
        strtoll(a.c_str(), &end, 10);
        if (*end) wrong = "not a whole number: " + a;
      }
    } else if (l.verb == "key" && l.args[0] != "up" && l.args[0] != "down" && l.args[0] != "power") {
      wrong = "key is up, down or power";
    } else if ((l.verb == "shot" || l.verb == "text") && l.args[0].find('/') != std::string::npos) {
      wrong = "a name cannot hold a slash";
    }
    if (!wrong.empty()) {
      fprintf(stderr, "lampsim: %s:%d: %s\n", path.c_str(), number, wrong.c_str());
      ok = false;
    }
    script.push_back(std::move(l));
  }
  return ok;
}

void scriptTask(void*) {
  while (machine->line < script.size()) {
    run(script[machine->line]);
    nextLine();
  }
  endBoot(Exit::ScriptDone);
}

bool scriptWhileAsleep() {
  if (machine->line < script.size() && script[machine->line].verb == "sleep") nextLine();
  while (machine->line < script.size()) {
    const Line& l = script[machine->line];
    if (l.verb == "wake" || (l.verb == "key" && l.args[0] == "power" && !machine->lineActed)) {
      machine->powerHeldUntilUs = machine->nowUs + (l.verb == "wake" ? 1500 : number(l, 1, 100)) * MS;
      machine->downHeld = l.verb == "wake" && !l.args.empty() && l.args[0] == "down";
      nextLine();
      return true;
    }
    if (l.verb == "wait") {
      if (!machine->lineActed) machine->lineUntilUs = machine->nowUs + strtoull(l.args[0].c_str(), nullptr, 10) * MS;
      machine->nowUs = std::max(machine->nowUs, machine->lineUntilUs);
    } else if (l.verb == "shot") {
      shot(l);
    } else if (l.verb == "text") {
      text(l);
    } else if (l.verb == "clock") {
      moveClock(l);
    } else if (l.verb == "battery") {
      machine->batteryPercent = static_cast<uint8_t>(std::clamp(number(l, 0), 0, 100));
    } else if (l.verb == "crash" || l.verb == "cmd") {
      fail("line " + std::to_string(l.number) + ": " + l.verb + ", but the device is asleep");
    } else if (l.verb != "idle" && !machine->lineActed) {
      event("ignored", "\"line\":%d,\"note\":\"asleep\"", l.number);
    }
    nextLine();
  }
  return false;
}

}  // namespace sim
