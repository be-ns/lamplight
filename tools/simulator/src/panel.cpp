// SSD1677 display controller and the glass behind it.
//
// The firmware's own driver talks to this over the fake SPI bus. A refresh
// looks at the two RAM planes and the waveform table exactly as they were
// loaded, and moves only the pixels that table drives: a pixel the table holds
// keeps whatever the glass showed before, so a wrong baseline stays visible.
#include <array>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../../../freeink-sdk/libs/display/FreeInkDisplay/src/lut/Ssd1677Luts.h"
#include "../../../freeink-sdk/libs/display/FreeInkDisplay/src/lut/X4ProTextAaLuts.h"
#include "sim.h"

namespace sim {
namespace {

// Shades for the panel's gray steps. The two image grays are the driver's own
// calibration for this panel (Ssd1677Driver::imageGrayLevels). The single gray
// of a text page has no published value; the middle is a guess.
constexpr uint8_t BLACK = 0, DARK = 89, TEXT_GRAY = 128, LIGHT = 204, WHITE = 255;
constexpr int HOLD = -1;

struct Waveform {
  const char* name;
  std::array<int, 4> row;  // what each table row does: a shade, or HOLD
  uint32_t ms;             // nominal length; the real one depends on temperature
};

struct Pending {
  bool active = false;
  std::vector<uint8_t> glass;
  std::string fields;
  std::string text;
} pending;

uint64_t lastActivityUs = 0;
bool warnedBusyWrite = false;

Panel& p() { return machine->panel; }

uint32_t tableFrames(const uint8_t* lut) {
  uint32_t frames = 0;
  for (int group = 0; group < 10; ++group) {
    const uint8_t* t = lut + 50 + group * 5;
    frames += (t[0] + t[1] + t[2] + t[3]) * (t[4] + 1);
  }
  return frames;
}

bool sameTable(const uint8_t* known) {
  // Rows the driver silenced (all zero) still belong to the same table.
  if (memcmp(p().lut + 50, known + 50, 50) != 0) return false;
  static const uint8_t silent[10] = {};
  for (int row = 0; row < 5; ++row) {
    if (memcmp(p().lut + row * 10, known + row * 10, 10) != 0 && memcmp(p().lut + row * 10, silent, 10) != 0)
      return false;
  }
  return true;
}

Waveform customWaveform() {
  using namespace freeink;
  const uint32_t ms = 100 + tableFrames(p().lut) * 20;
  // Rows are picked by RED bit * 2 + BW bit. A nudge of two frames on a pixel
  // that is meant to stay counts as a hold: it could not turn black to white.
  const struct {
    const char* name;
    const uint8_t* table;
    std::array<int, 4> row;
  } known[] = {
      {"text", kTextSsd1677Normal, {BLACK, HOLD, TEXT_GRAY, WHITE}},
      {"text_first", kTextSsd1677First, {BLACK, HOLD, TEXT_GRAY, WHITE}},
      {"text_periodic", kTextSsd1677Periodic, {BLACK, HOLD, TEXT_GRAY, WHITE}},
      {"text_clean", kTextSsd1677Clean, {BLACK, HOLD, TEXT_GRAY, WHITE}},
      {"text", kX4ProTextSsd1677, {BLACK, HOLD, TEXT_GRAY, WHITE}},
      {"gray_overlay", lut_grayscale, {HOLD, LIGHT, LIGHT, DARK}},
      {"gray_image", lut_factory_quality, {WHITE, LIGHT, DARK, BLACK}},
  };
  for (const auto& k : known) {
    if (!sameTable(k.table)) continue;
    Waveform w{k.name, k.row, ms};
    for (int row = 0; row < 4; ++row) {
      static const uint8_t silent[10] = {};
      if (memcmp(p().lut + row * 10, silent, 10) == 0) w.row[row] = HOLD;
    }
    return w;
  }
  event("panel_unknown_waveform", "\"first\":%u", p().lut[0]);
  return {"unknown", {BLACK, WHITE, BLACK, WHITE}, ms};
}

// The built-in table loaded last. A page turn loads the partial one, then
// blanks its first row.
struct {
  bool partialRowSilenced = false;
  bool partialLoaded = false;
} otp;

void finishPending() {
  if (!pending.active) return;
  pending.active = false;
  memcpy(p().glass, pending.glass.data(), pending.glass.size());
  snprintf(machine->shownText, sizeof(machine->shownText), "%s", pending.text.c_str());
  event("refresh", "%s", pending.fields.c_str());
}

void refresh() {
  const uint8_t ctrl2 = p().ctrl2;
  if (ctrl2 & 0x10) {  // load a built-in table
    p().lutLoaded = false;
    otp.partialLoaded = (ctrl2 & 0x08) != 0;
    otp.partialRowSilenced = false;
  }
  if (!(ctrl2 & 0x04)) {
    p().busyUntilUs = nowUs() + ((ctrl2 & 0xC0) ? 60000 : 20000);
    return;
  }

  Waveform wave;
  if (p().lutLoaded) {
    wave = customWaveform();
  } else if (otp.partialLoaded) {
    // It drives every pixel to its target, also one that does not change. The
    // turn planes hold only the changed pixels; the rest meet the silent row.
    wave = otp.partialRowSilenced ? Waveform{"turn", {HOLD, WHITE, BLACK, WHITE}, 400}
                                  : Waveform{"fast", {BLACK, WHITE, BLACK, WHITE}, 500};
  } else if (ctrl2 & 0x20) {
    wave = {"full", {BLACK, WHITE, BLACK, WHITE}, 1800};
  } else {
    wave = {"half", {BLACK, WHITE, BLACK, WHITE}, 1500};
  }

  const bool bypassRed = (p().ctrl1a & 0x40) != 0;
  pending.glass.assign(&p().glass[0][0], &p().glass[0][0] + sizeof(p().glass));
  int left = PORTRAIT_W, top = PORTRAIT_H, right = -1, bottom = -1;
  uint32_t changed = 0;
  for (int y = 0; y < PANEL_H; ++y) {
    const size_t rowOffset = static_cast<size_t>(PANEL_H - 1 - y) * (PANEL_W / 8);  // gates run bottom up
    for (int x = 0; x < PANEL_W; ++x) {
      const size_t at = rowOffset + x / 8;
      const int shift = 7 - x % 8;
      const int bw = (p().ram[0][at] >> shift) & 1;
      const int red = bypassRed ? 0 : (p().ram[1][at] >> shift) & 1;
      const int shade = wave.row[red * 2 + bw];
      uint8_t& pixel = pending.glass[static_cast<size_t>(y) * PANEL_W + x];
      if (shade == HOLD || pixel == shade) continue;
      pixel = static_cast<uint8_t>(shade);
      ++changed;
      const int px = PANEL_H - 1 - y, py = x;  // portrait
      left = std::min(left, px);
      right = std::max(right, px);
      top = std::min(top, py);
      bottom = std::max(bottom, py);
    }
  }
  char fields[256];
  if (changed) {
    snprintf(fields, sizeof(fields),
             "\"mode\":\"%s\",\"start\":%llu,\"nominal_ms\":%u,\"changed\":%u,\"region\":[%d,%d,%d,%d]", wave.name,
             static_cast<unsigned long long>(nowMs()), wave.ms, changed, left, top, right - left + 1, bottom - top + 1);
  } else {
    snprintf(fields, sizeof(fields), "\"mode\":\"%s\",\"start\":%llu,\"nominal_ms\":%u,\"changed\":0,\"region\":null",
             wave.name, static_cast<unsigned long long>(nowMs()), wave.ms);
  }
  pending.fields = fields;
  pending.text = drawnText();
  pending.active = true;
  warnedBusyWrite = false;
  p().busyUntilUs = nowUs() + wave.ms * 1000ull;
  at(p().busyUntilUs, finishPending);
}

void startCommand(uint8_t c) {
  p().command = c;
  p().argCount = 0;
  if (c == 0x20) {
    refresh();
    const uint64_t until = p().busyUntilUs;
    inputLevelChanged(PIN_EPD_BUSY, 1);
    at(until, [] { inputLevelChanged(PIN_EPD_BUSY, 0); });
  } else if (c == 0x12) {
    p().entryMode = 0x03;
    p().ctrl1a = 0;
    p().busyUntilUs = nowUs() + 1000;
  }
}

void fillWindow(int plane, uint8_t arg) {
  memset(p().ram[plane], (arg & 0x80) ? 0xFF : 0x00, PLANE_BYTES);
  p().busyUntilUs = nowUs() + 5000;
}

void writeRamByte(int plane, uint8_t value) {
  Panel& s = p();
  if (s.xCount < PANEL_W && s.yCount < PANEL_H)
    s.ram[plane][static_cast<size_t>(s.yCount) * (PANEL_W / 8) + s.xCount / 8] = value;
  // Column first, then row, wrapping inside the window.
  const bool xUp = (s.entryMode & 1) != 0, yUp = (s.entryMode & 2) != 0;
  if (s.xCount / 8 == s.xEnd / 8) {
    s.xCount = s.xStart;
    if (s.yCount == s.yEnd) {
      s.yCount = s.yStart;
    } else {
      s.yCount = static_cast<uint16_t>(yUp ? s.yCount + 1 : s.yCount - 1);
    }
  } else {
    s.xCount = static_cast<uint16_t>(xUp ? s.xCount + 8 : s.xCount - 8);
  }
}

void argument(uint8_t v) {
  Panel& s = p();
  const uint32_t n = s.argCount++;
  if (n < sizeof(s.args)) s.args[n] = v;
  const auto word = [&](int i) { return static_cast<uint16_t>(s.args[i] | (s.args[i + 1] << 8)); };
  switch (s.command) {
    case 0x24:
      writeRamByte(0, v);
      break;
    case 0x26:
      writeRamByte(1, v);
      break;
    case 0x10:
      s.asleep = v != 0;
      if ((v & 3) == 3) memset(s.ram, 0xA5, sizeof(s.ram));  // this sleep depth forgets both planes
      break;
    case 0x11:
      s.entryMode = v;
      break;
    case 0x21:
      if (n == 0) s.ctrl1a = v;
      break;
    case 0x22:
      s.ctrl2 = v;
      break;
    case 0x32:
      if (n < sizeof(s.lut)) s.lut[n] = v;
      if (n == 104) s.lutLoaded = true;
      if (n == 9 && !s.lutLoaded) {
        static const uint8_t silent[10] = {};
        otp.partialRowSilenced = memcmp(s.lut, silent, 10) == 0;
      }
      break;
    case 0x44:
      if (n == 3) s.xStart = word(0), s.xEnd = word(2);
      break;
    case 0x45:
      if (n == 3) s.yStart = word(0), s.yEnd = word(2);
      break;
    case 0x4E:
      if (n == 1) s.xCount = word(0);
      break;
    case 0x4F:
      if (n == 1) s.yCount = word(0);
      break;
    case 0x46:
      fillWindow(0, v);
      break;
    case 0x47:
      fillWindow(1, v);
      break;
    default:
      break;
  }
}

// --- PNG: 8-bit gray, "up" filter, run-length deflate with fixed codes -------

class BitWriter {
 public:
  std::vector<uint8_t> out;
  void bits(uint32_t v, int n) {
    hold |= static_cast<uint64_t>(v) << count;
    count += n;
    while (count >= 8) {
      out.push_back(static_cast<uint8_t>(hold));
      hold >>= 8;
      count -= 8;
    }
  }
  void code(uint32_t v, int n) {  // Huffman codes go in top bit first
    uint32_t r = 0;
    for (int i = 0; i < n; ++i) r |= ((v >> i) & 1) << (n - 1 - i);
    bits(r, n);
  }
  void symbol(int s) {
    if (s < 144)
      code(0x30 + s, 8);
    else if (s < 256)
      code(0x190 + s - 144, 9);
    else if (s < 280)
      code(s - 256, 7);
    else
      code(0xC0 + s - 280, 8);
  }
  void repeatPrevious(int length) {  // 3..258 bytes, distance 1
    static const int base[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                               31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const int extra[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    int i = 28;
    while (base[i] > length) --i;
    symbol(257 + i);
    bits(length - base[i], extra[i]);
    code(0, 5);
  }
  void finish() {
    if (count) bits(0, 8 - count);
  }

 private:
  uint64_t hold = 0;
  int count = 0;
};

uint32_t crc32(const uint8_t* data, size_t n, uint32_t crc) {
  crc = ~crc;
  while (n--) {
    crc ^= *data++;
    for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
  }
  return ~crc;
}

void bigEndian(std::vector<uint8_t>& out, uint32_t v) {
  for (int s = 24; s >= 0; s -= 8) out.push_back(static_cast<uint8_t>(v >> s));
}

void chunk(std::vector<uint8_t>& png, const char* type, const std::vector<uint8_t>& body) {
  bigEndian(png, static_cast<uint32_t>(body.size()));
  const size_t start = png.size();
  png.insert(png.end(), type, type + 4);
  png.insert(png.end(), body.begin(), body.end());
  bigEndian(png, crc32(png.data() + start, png.size() - start, 0));
}

}  // namespace

void panelByte(bool isData, uint8_t value) {
  lastActivityUs = nowUs();
  if (p().asleep) return;  // deaf until a reset pulse
  if (nowUs() < p().busyUntilUs && pending.active && !warnedBusyWrite) {
    warnedBusyWrite = true;
    event("panel_write_while_busy", "\"%s\":%u", isData ? "data_for" : "command", isData ? p().command : value);
  }
  if (isData)
    argument(value);
  else
    startCommand(value);
}

void panelReset() {
  p().asleep = false;
  p().lutLoaded = false;
  p().busyUntilUs = nowUs() + 1000;
}

bool panelBusy() { return nowUs() < p().busyUntilUs; }
int panelBusyLevel() { return panelBusy() ? 1 : 0; }
uint64_t panelLastActivityUs() { return lastActivityUs ? std::max(lastActivityUs, p().busyUntilUs) : 0; }
void panelSettle() { finishPending(); }

bool writePng(const std::string& path) {
  BitWriter z;
  z.bits(0x0178, 16);
  z.bits(1, 1);
  z.bits(1, 2);
  uint32_t a = 1, b = 0;
  int previous = -1, run = 0;
  const auto flushRun = [&] {
    while (run >= 3) {
      const int n = std::min(run, 258);
      z.repeatPrevious(n);
      run -= n;
    }
    while (run) z.symbol(previous), --run;
  };
  const auto put = [&](uint8_t v) {
    a = (a + v) % 65521;
    b = (b + a) % 65521;
    if (v == previous) {
      ++run;
      return;
    }
    flushRun();
    z.symbol(v);
    previous = v;
  };
  // The panel sits sideways: portrait (x, y) is glass column y, row 479 - x.
  const auto pixel = [](int x, int y) { return p().glass[PANEL_H - 1 - x][y]; };
  for (int y = 0; y < PORTRAIT_H; ++y) {
    put(2);
    for (int x = 0; x < PORTRAIT_W; ++x) put(static_cast<uint8_t>(pixel(x, y) - (y ? pixel(x, y - 1) : 0)));
  }
  flushRun();
  z.symbol(256);
  z.finish();
  bigEndian(z.out, (b << 16) | a);

  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  std::vector<uint8_t> header;
  bigEndian(header, PORTRAIT_W);
  bigEndian(header, PORTRAIT_H);
  header.insert(header.end(), {8, 0, 0, 0, 0});
  chunk(png, "IHDR", header);
  chunk(png, "IDAT", z.out);
  chunk(png, "IEND", {});
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = fwrite(png.data(), 1, png.size(), f) == png.size();
  return fclose(f) == 0 && ok;
}

}  // namespace sim
