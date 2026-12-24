// What the firmware expects from ESP-IDF and the Arduino core around the chips:
// heap figures, resets and sleep, clock, random numbers, flash, settings (NVS).
#include <Arduino.h>
#include <ESPmDNS.h>
#include <MD5Builder.h>
#include <Network.h>
#include <Preferences.h>
#include <WiFi.h>
#include <base64.h>
#include <esp_mac.h>
#include <esp_ota_ops.h>
#include <esp_random.h>
#include <esp_rom_crc.h>
#include <esp_rom_sys.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha256.h>
#include <sys/time.h>

#include <map>

#include "sim.h"

using namespace sim;

EspClass ESP;
NetworkManager Network;
WiFiClass WiFi;
MDNSResponder MDNS;
const String emptyString;

const char* esp_err_to_name(esp_err_t code) {
  switch (code) {
    case ESP_OK:
      return "ESP_OK";
    case ESP_FAIL:
      return "ESP_FAIL";
    case ESP_ERR_NO_MEM:
      return "ESP_ERR_NO_MEM";
    case ESP_ERR_INVALID_ARG:
      return "ESP_ERR_INVALID_ARG";
    case ESP_ERR_INVALID_STATE:
      return "ESP_ERR_INVALID_STATE";
    case ESP_ERR_NOT_FOUND:
      return "ESP_ERR_NOT_FOUND";
    case ESP_ERR_NOT_SUPPORTED:
      return "ESP_ERR_NOT_SUPPORTED";
    case ESP_ERR_TIMEOUT:
      return "ESP_ERR_TIMEOUT";
    case ESP_ERR_NVS_NOT_FOUND:
      return "ESP_ERR_NVS_NOT_FOUND";
    default:
      return "UNKNOWN ERROR";
  }
}

// --- Memory ---------------------------------------------------------------------
// Fixed figures, as measured on a device at Home. Nothing here runs out.

constexpr size_t INTERNAL_TOTAL = 320 * 1024, INTERNAL_FREE = 122 * 1024, INTERNAL_BLOCK = 80 * 1024;
constexpr size_t PSRAM_TOTAL = 8 * 1024 * 1024, PSRAM_FREE = 6 * 1024 * 1024, PSRAM_BLOCK = 4 * 1024 * 1024;

static size_t heapFigure(uint32_t caps, size_t internal, size_t psram, bool sum) {
  const bool inside = (caps & MALLOC_CAP_SPIRAM) == 0;
  const bool outside = (caps & (MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_EXEC)) == 0;
  if (sum) return (inside ? internal : 0) + (outside ? psram : 0);
  return std::max(inside ? internal : 0, outside ? psram : 0);
}
extern "C" {
void* heap_caps_malloc(size_t n, uint32_t) { return malloc(n); }
void* heap_caps_calloc(size_t n, size_t size, uint32_t) { return calloc(n, size); }
void* heap_caps_realloc(void* p, size_t n, uint32_t) { return realloc(p, n); }
void* heap_caps_aligned_alloc(size_t align, size_t n, uint32_t) {
  return aligned_alloc(align, (n + align - 1) / align * align);
}
void heap_caps_free(void* p) { free(p); }
size_t heap_caps_get_free_size(uint32_t caps) { return heapFigure(caps, INTERNAL_FREE, PSRAM_FREE, true); }
size_t heap_caps_get_minimum_free_size(uint32_t caps) { return heapFigure(caps, INTERNAL_FREE, PSRAM_FREE, true); }
size_t heap_caps_get_largest_free_block(uint32_t caps) { return heapFigure(caps, INTERNAL_BLOCK, PSRAM_BLOCK, false); }
size_t heap_caps_get_total_size(uint32_t caps) { return heapFigure(caps, INTERNAL_TOTAL, PSRAM_TOTAL, true); }
bool heap_caps_check_integrity_all(bool) { return true; }
}
uint32_t EspClass::getFreeHeap() { return INTERNAL_FREE; }
uint32_t EspClass::getHeapSize() { return INTERNAL_TOTAL; }
uint32_t EspClass::getMinFreeHeap() { return INTERNAL_FREE; }
uint32_t EspClass::getMaxAllocHeap() { return INTERNAL_BLOCK; }
uint32_t EspClass::getFreePsram() { return PSRAM_FREE; }
uint32_t EspClass::getPsramSize() { return PSRAM_TOTAL; }
uint32_t EspClass::getMinFreePsram() { return PSRAM_FREE; }
uint32_t EspClass::getMaxAllocPsram() { return PSRAM_BLOCK; }
uint32_t esp_get_free_heap_size() { return INTERNAL_FREE; }
uint32_t esp_get_minimum_free_heap_size() { return INTERNAL_FREE; }
void* ps_malloc(size_t n) { return malloc(n); }
void* ps_calloc(size_t n, size_t size) { return calloc(n, size); }
void* ps_realloc(void* p, size_t n) { return realloc(p, n); }

// --- Reset and sleep ---------------------------------------------------------------

esp_reset_reason_t esp_reset_reason() { return static_cast<esp_reset_reason_t>(machine->resetReason); }
void esp_restart() { endBoot(Exit::Restart); }
void EspClass::restart() { endBoot(Exit::Restart); }
esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause() {
  return static_cast<esp_sleep_wakeup_cause_t>(machine->wakeCause);
}
uint64_t esp_sleep_get_ext1_wakeup_status() {
  return machine->wakeCause == ESP_SLEEP_WAKEUP_EXT1 ? 1ull << PIN_POWER : 0;
}
static bool powerWakes = false;
esp_err_t esp_sleep_enable_ext1_wakeup(uint64_t mask, esp_sleep_ext1_wakeup_mode_t) {
  powerWakes = (mask >> PIN_POWER) & 1;
  return ESP_OK;
}
esp_err_t esp_sleep_enable_timer_wakeup(uint64_t) { return ESP_OK; }
esp_err_t esp_sleep_enable_gpio_wakeup() { return ESP_OK; }
esp_err_t esp_sleep_disable_wakeup_source(esp_sleep_source_t) { return ESP_OK; }
esp_err_t esp_light_sleep_start() { return ESP_ERR_NOT_SUPPORTED; }
void esp_deep_sleep_start() {
  if (!powerWakes) event("error", "\"note\":\"deep sleep without the power button armed: it can never wake\"");
  endBoot(Exit::DeepSleep);
}

static uint32_t cpuMhz = 240;
uint32_t getCpuFrequencyMhz() { return cpuMhz; }
bool setCpuFrequencyMhz(uint32_t mhz) {
  cpuMhz = mhz;
  return true;
}
uint32_t getApbFrequency() { return 80000000; }

// --- Clock ----------------------------------------------------------------------------
// These stand in front of the C library's own, so nothing reads the host clock.

static int64_t wallUs() { return machine->systemClockBaseUs + static_cast<int64_t>(nowUs()); }
extern "C" {
time_t time(time_t* out) {
  const time_t t = static_cast<time_t>(wallUs() / 1000000);
  if (out) *out = t;
  return t;
}
int gettimeofday(struct timeval* tv, void*) {
  tv->tv_sec = static_cast<time_t>(wallUs() / 1000000);
  tv->tv_usec = static_cast<suseconds_t>(wallUs() % 1000000);
  return 0;
}
int settimeofday(const struct timeval* tv, const struct timezone*) {
  if (tv) machine->systemClockBaseUs = tv->tv_sec * 1000000ll + tv->tv_usec - static_cast<int64_t>(nowUs());
  return 0;
}
}
void configTime(long, int, const char*, const char*, const char*) {}
void configTzTime(const char* tz, const char*, const char*, const char*) {
  setenv("TZ", tz, 1);
  tzset();
}
bool getLocalTime(struct tm* out, uint32_t) {
  const time_t now = time(nullptr);
  localtime_r(&now, out);
  return out->tm_year > 116;
}

// --- Identity and random numbers ---------------------------------------------------------

esp_err_t esp_efuse_mac_get_default(uint8_t* mac) {
  const uint8_t m[6] = {0x02, 0x00, 0x00, 0x00, 0x00, 0x01};
  memcpy(mac, m, sizeof(m));
  return ESP_OK;
}
esp_err_t esp_read_mac(uint8_t* mac, esp_mac_type_t type) {
  esp_efuse_mac_get_default(mac);
  mac[5] = static_cast<uint8_t>(mac[5] + type);
  return ESP_OK;
}
uint64_t EspClass::getEfuseMac() { return 0x010000000002ull; }

uint32_t esp_random() {  // xorshift: the same numbers every run
  uint64_t& s = machine->randomState;
  s ^= s << 13;
  s ^= s >> 7;
  s ^= s << 17;
  return static_cast<uint32_t>(s >> 16);
}
void esp_fill_random(void* out, size_t n) {
  auto* p = static_cast<uint8_t*>(out);
  while (n--) *p++ = static_cast<uint8_t>(esp_random());
}
long random(long howBig) { return howBig ? static_cast<long>(esp_random() % static_cast<uint32_t>(howBig)) : 0; }
long random(long low, long high) { return low >= high ? low : low + random(high - low); }
void randomSeed(unsigned long) {}

int esp_rom_printf(const char* format, ...) {
  char line[512];
  va_list args;
  va_start(args, format);
  const int n = vsnprintf(line, sizeof(line), format, args);
  va_end(args);
  if (n > 0) serialOutput(reinterpret_cast<const uint8_t*>(line), std::min<size_t>(n, sizeof(line) - 1));
  return n;
}
void esp_rom_delay_us(uint32_t us) { tick(us); }

// --- Checksums ------------------------------------------------------------------------------

uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t* data, uint32_t n) {
  crc = ~crc;
  while (n--) {
    crc ^= *data++;
    for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
  }
  return ~crc;
}

static void sha256Block(uint32_t* h, const unsigned char* p) {
  static const uint32_t k[64] = {
      0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
      0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
      0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
      0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
      0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
      0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
      0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
      0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
  const auto rot = [](uint32_t v, int n) { return (v >> n) | (v << (32 - n)); };
  uint32_t w[64];
  for (int i = 0; i < 16; ++i)
    w[i] = (uint32_t(p[i * 4]) << 24) | (p[i * 4 + 1] << 16) | (p[i * 4 + 2] << 8) | p[i * 4 + 3];
  for (int i = 16; i < 64; ++i) {
    const uint32_t a = w[i - 15], b = w[i - 2];
    w[i] = w[i - 16] + (rot(a, 7) ^ rot(a, 18) ^ (a >> 3)) + w[i - 7] + (rot(b, 17) ^ rot(b, 19) ^ (b >> 10));
  }
  uint32_t s[8];
  memcpy(s, h, sizeof(s));
  for (int i = 0; i < 64; ++i) {
    const uint32_t t1 =
        s[7] + (rot(s[4], 6) ^ rot(s[4], 11) ^ rot(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + k[i] + w[i];
    const uint32_t t2 =
        (rot(s[0], 2) ^ rot(s[0], 13) ^ rot(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
    memmove(s + 1, s, 7 * sizeof(uint32_t));
    s[4] += t1;
    s[0] = t1 + t2;
  }
  for (int i = 0; i < 8; ++i) h[i] += s[i];
}
void mbedtls_sha256_init(mbedtls_sha256_context* c) { memset(c, 0, sizeof(*c)); }
void mbedtls_sha256_free(mbedtls_sha256_context*) {}
int mbedtls_sha256_starts(mbedtls_sha256_context* c, int) {
  static const uint32_t start[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  memcpy(c->state, start, sizeof(start));
  c->total = 0;
  return 0;
}
int mbedtls_sha256_update(mbedtls_sha256_context* c, const unsigned char* data, size_t n) {
  while (n--) {
    c->pending[c->total++ % 64] = *data++;
    if (c->total % 64 == 0) sha256Block(c->state, c->pending);
  }
  return 0;
}
int mbedtls_sha256_finish(mbedtls_sha256_context* c, unsigned char* out) {
  const uint64_t bits = c->total * 8;
  unsigned char pad = 0x80;
  mbedtls_sha256_update(c, &pad, 1);
  pad = 0;
  while (c->total % 64 != 56) mbedtls_sha256_update(c, &pad, 1);
  for (int i = 7; i >= 0; --i) {
    const unsigned char b = static_cast<unsigned char>(bits >> (i * 8));
    mbedtls_sha256_update(c, &b, 1);
  }
  for (int i = 0; i < 32; ++i) out[i] = static_cast<unsigned char>(c->state[i / 4] >> (24 - i % 4 * 8));
  return 0;
}
int mbedtls_sha256(const unsigned char* data, size_t n, unsigned char* out, int) {
  mbedtls_sha256_context c;
  mbedtls_sha256_starts(&c, 0);
  mbedtls_sha256_update(&c, data, n);
  return mbedtls_sha256_finish(&c, out);
}

void MD5Builder::begin() {
  state[0] = 0x67452301;
  state[1] = 0xefcdab89;
  state[2] = 0x98badcfe;
  state[3] = 0x10325476;
  total = 0;
}
void MD5Builder::block(const uint8_t* p) {
  static const int shift[16] = {7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21};
  uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
  for (int i = 0; i < 64; ++i) {
    uint32_t f;
    int g;
    if (i < 16)
      f = (b & c) | (~b & d), g = i;
    else if (i < 32)
      f = (d & b) | (~d & c), g = (5 * i + 1) % 16;
    else if (i < 48)
      f = b ^ c ^ d, g = (3 * i + 5) % 16;
    else
      f = c ^ (b | ~d), g = (7 * i) % 16;
    uint32_t m;
    memcpy(&m, p + g * 4, 4);
    const uint32_t constant = static_cast<uint32_t>(std::floor(std::fabs(std::sin(i + 1.0)) * 4294967296.0));
    f += a + constant + m;
    a = d;
    d = c;
    c = b;
    const int s = shift[i / 16 * 4 + i % 4];
    b += (f << s) | (f >> (32 - s));
  }
  state[0] += a;
  state[1] += b;
  state[2] += c;
  state[3] += d;
}
void MD5Builder::add(const uint8_t* data, size_t n) {
  while (n--) {
    pending[total++ % 64] = *data++;
    if (total % 64 == 0) block(pending);
  }
}
void MD5Builder::calculate() {
  const uint64_t bits = total * 8;
  uint8_t pad = 0x80;
  add(&pad, 1);
  pad = 0;
  while (total % 64 != 56) add(&pad, 1);
  add(reinterpret_cast<const uint8_t*>(&bits), 8);
  memcpy(digest, state, 16);
}
void MD5Builder::getChars(char* out) const {
  for (int i = 0; i < 16; ++i) snprintf(out + i * 2, 3, "%02x", digest[i]);
}
String MD5Builder::toString() const {
  char out[33];
  getChars(out);
  return String(out);
}

// --- Base64 ------------------------------------------------------------------------------------

static const char BASE64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
String base64::encode(const uint8_t* data, size_t n) {
  String out;
  for (size_t i = 0; i < n; i += 3) {
    const uint32_t v = (data[i] << 16) | ((i + 1 < n ? data[i + 1] : 0) << 8) | (i + 2 < n ? data[i + 2] : 0);
    out += BASE64[(v >> 18) & 63];
    out += BASE64[(v >> 12) & 63];
    out += i + 1 < n ? BASE64[(v >> 6) & 63] : '=';
    out += i + 2 < n ? BASE64[v & 63] : '=';
  }
  return out;
}
int mbedtls_base64_encode(unsigned char* dst, size_t room, size_t* used, const unsigned char* src, size_t n) {
  const String s = base64::encode(src, n);
  *used = s.length();
  if (room < s.length() + 1) {
    *used = s.length() + 1;
    return MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL;
  }
  memcpy(dst, s.c_str(), s.length() + 1);
  return 0;
}
int mbedtls_base64_decode(unsigned char* dst, size_t room, size_t* used, const unsigned char* src, size_t n) {
  std::vector<uint8_t> out;
  uint32_t hold = 0;
  int bits = 0;
  bool ended = false;
  for (size_t i = 0; i < n; ++i) {
    const unsigned char c = src[i];
    if (c == '\r' || c == '\n') continue;
    if (c == '=') {
      ended = true;
      continue;
    }
    const char* at = c ? strchr(BASE64, c) : nullptr;
    if (!at || ended) return MBEDTLS_ERR_BASE64_INVALID_CHARACTER;
    hold = (hold << 6) | static_cast<uint32_t>(at - BASE64);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<uint8_t>(hold >> bits));
    }
  }
  *used = out.size();
  if (room < out.size()) return MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL;
  if (!out.empty()) memcpy(dst, out.data(), out.size());
  return 0;
}

// --- Flash ------------------------------------------------------------------------------------------

static const esp_partition_t partitions[] = {
    {ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, 0x9000, 0x5000, 4096, "nvs", false},
    {ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, 0x10000, 0x640000, 4096, "app0", false},
    {ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, 0x650000, 0x640000, 4096, "app1", false},
    {ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, 0xc90000, 0x360000, 4096, "spiffs", false},
};
const esp_partition_t* esp_partition_find_first(esp_partition_type_t type, esp_partition_subtype_t subtype,
                                                const char* label) {
  for (const auto& p : partitions) {
    if ((type == ESP_PARTITION_TYPE_ANY || p.type == type) &&
        (subtype == ESP_PARTITION_SUBTYPE_ANY || p.subtype == subtype) && (!label || strcmp(label, p.label) == 0))
      return &p;
  }
  return nullptr;
}
const esp_partition_t* esp_ota_get_running_partition() { return &partitions[1]; }
const esp_partition_t* esp_ota_get_boot_partition() { return &partitions[1]; }
const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t*) { return &partitions[2]; }
// Flash reads as erased and refuses writes.
esp_err_t esp_partition_read(const esp_partition_t*, size_t, void* out, size_t n) {
  memset(out, 0xFF, n);
  return ESP_OK;
}
esp_err_t esp_partition_write(const esp_partition_t*, size_t, const void*, size_t) { return ESP_FAIL; }
esp_err_t esp_partition_erase_range(const esp_partition_t*, size_t, size_t) { return ESP_FAIL; }
esp_err_t esp_partition_mmap(const esp_partition_t*, size_t, size_t, esp_partition_mmap_memory_t, const void**,
                             esp_partition_mmap_handle_t*) {
  return ESP_ERR_NOT_SUPPORTED;
}
void esp_partition_munmap(esp_partition_mmap_handle_t) {}

// --- NVS ------------------------------------------------------------------------------------------------
// One text file: namespace, key, type, bytes in hex.

namespace {
struct Entry {
  char type;
  std::vector<uint8_t> bytes;
};
std::map<std::pair<std::string, std::string>, Entry> store;
struct Handle {
  std::string space;
  bool writable;
};
std::map<nvs_handle_t, Handle> handles;
nvs_handle_t nextHandle = 1;
std::string storePath;

void saveStore() {
  FILE* f = fopen((storePath + ".new").c_str(), "wb");
  if (!f) return;
  for (const auto& [name, e] : store) {
    fprintf(f, "%s %s %c ", name.first.c_str(), name.second.c_str(), e.type);
    for (uint8_t b : e.bytes) fprintf(f, "%02x", b);
    fputc('\n', f);
  }
  fclose(f);
  rename((storePath + ".new").c_str(), storePath.c_str());
}

esp_err_t setEntry(nvs_handle_t h, const char* key, char type, const void* v, size_t n) {
  const auto it = handles.find(h);
  if (it == handles.end()) return ESP_ERR_NVS_INVALID_HANDLE;
  if (!it->second.writable) return ESP_ERR_NVS_READ_ONLY;
  if (strlen(key) > 15) {
    event("error", "\"note\":\"NVS key %s is longer than 15 characters\"", key);
    return ESP_ERR_INVALID_ARG;
  }
  const auto* p = static_cast<const uint8_t*>(v);
  store[{it->second.space, key}] = {type, {p, p + n}};
  saveStore();
  return ESP_OK;
}
const Entry* findEntry(nvs_handle_t h, const char* key) {
  const auto it = handles.find(h);
  if (it == handles.end()) return nullptr;
  const auto e = store.find({it->second.space, key});
  return e == store.end() ? nullptr : &e->second;
}
esp_err_t getNumber(nvs_handle_t h, const char* key, void* v, size_t n) {
  const Entry* e = findEntry(h, key);
  if (!e || e->bytes.size() != n) return ESP_ERR_NVS_NOT_FOUND;
  memcpy(v, e->bytes.data(), n);
  return ESP_OK;
}
esp_err_t getBytesOf(nvs_handle_t h, const char* key, void* v, size_t* n) {
  const Entry* e = findEntry(h, key);
  if (!e) return ESP_ERR_NVS_NOT_FOUND;
  const size_t room = *n;
  *n = e->bytes.size();
  if (!v) return ESP_OK;
  if (room < e->bytes.size()) return ESP_ERR_NVS_INVALID_LENGTH;
  memcpy(v, e->bytes.data(), e->bytes.size());
  return ESP_OK;
}
}  // namespace

void sim::nvsLoad(const std::string& path) {
  storePath = path;
  store.clear();
  FILE* f = fopen(path.c_str(), "rb");
  if (!f) return;
  std::string line;
  for (int c; (c = fgetc(f)) != EOF;) {
    if (c != '\n') {
      line += static_cast<char>(c);
      continue;
    }
    const size_t a = line.find(' '), b = line.find(' ', a + 1);
    if (a != std::string::npos && b != std::string::npos && b + 3 <= line.size()) {
      Entry e{line[b + 1], {}};
      for (size_t i = b + 3; i + 1 < line.size(); i += 2)
        e.bytes.push_back(static_cast<uint8_t>(strtoul(line.substr(i, 2).c_str(), nullptr, 16)));
      store[{line.substr(0, a), line.substr(a + 1, b - a - 1)}] = std::move(e);
    }
    line.clear();
  }
  fclose(f);
}

esp_err_t nvs_open(const char* space, nvs_open_mode_t mode, nvs_handle_t* out) {
  if (mode == NVS_READONLY) {
    const auto it = store.lower_bound({space, ""});
    if (it == store.end() || it->first.first != space) return ESP_ERR_NVS_NOT_FOUND;
  }
  *out = nextHandle++;
  handles[*out] = {space, mode == NVS_READWRITE};
  return ESP_OK;
}
void nvs_close(nvs_handle_t h) { handles.erase(h); }
esp_err_t nvs_commit(nvs_handle_t) { return ESP_OK; }
esp_err_t nvs_erase_key(nvs_handle_t h, const char* key) {
  if (!findEntry(h, key)) return ESP_ERR_NVS_NOT_FOUND;
  store.erase({handles[h].space, key});
  saveStore();
  return ESP_OK;
}
esp_err_t nvs_erase_all(nvs_handle_t h) {
  const std::string space = handles[h].space;
  std::erase_if(store, [&](const auto& e) { return e.first.first == space; });
  saveStore();
  return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t h, const char* key, const void* v, size_t n) { return setEntry(h, key, 'B', v, n); }
esp_err_t nvs_get_blob(nvs_handle_t h, const char* key, void* v, size_t* n) { return getBytesOf(h, key, v, n); }
esp_err_t nvs_set_str(nvs_handle_t h, const char* key, const char* v) {
  return setEntry(h, key, 'S', v, strlen(v) + 1);
}
esp_err_t nvs_get_str(nvs_handle_t h, const char* key, char* v, size_t* n) { return getBytesOf(h, key, v, n); }
esp_err_t nvs_set_u8(nvs_handle_t h, const char* key, uint8_t v) { return setEntry(h, key, 'U', &v, 1); }
esp_err_t nvs_get_u8(nvs_handle_t h, const char* key, uint8_t* v) { return getNumber(h, key, v, 1); }
esp_err_t nvs_set_u32(nvs_handle_t h, const char* key, uint32_t v) { return setEntry(h, key, 'U', &v, 4); }
esp_err_t nvs_get_u32(nvs_handle_t h, const char* key, uint32_t* v) { return getNumber(h, key, v, 4); }

bool Preferences::begin(const char* space, bool ro, const char*) {
  if (handle) return false;
  readOnly = ro;
  if (nvs_open(space, ro ? NVS_READONLY : NVS_READWRITE, &handle) == ESP_OK) return true;
  handle = 0;
  return false;
}
void Preferences::end() {
  if (handle) nvs_close(handle);
  handle = 0;
}
bool Preferences::clear() { return handle && !readOnly && nvs_erase_all(handle) == ESP_OK; }
bool Preferences::remove(const char* key) { return handle && !readOnly && nvs_erase_key(handle, key) == ESP_OK; }
bool Preferences::isKey(const char* key) { return handle && findEntry(handle, key); }
size_t Preferences::put(const char* key, char type, const void* v, size_t n) {
  return handle && !readOnly && setEntry(handle, key, type, v, n) == ESP_OK ? n : 0;
}
bool Preferences::get(const char* key, void* v, size_t n) { return handle && getNumber(handle, key, v, n) == ESP_OK; }
size_t Preferences::putBytes(const char* key, const void* v, size_t n) { return put(key, 'B', v, n); }
size_t Preferences::getBytesLength(const char* key) {
  const Entry* e = handle ? findEntry(handle, key) : nullptr;
  return e ? e->bytes.size() : 0;
}
size_t Preferences::getBytes(const char* key, void* v, size_t max) {
  size_t n = getBytesLength(key);
  if (!v || !max) return n;
  if (n > max) return 0;
  return n && nvs_get_blob(handle, key, v, &max) == ESP_OK ? n : 0;
}
size_t Preferences::putString(const char* key, const char* v) {
  return put(key, 'S', v, strlen(v) + 1) ? strlen(v) : 0;
}
String Preferences::getString(const char* key, const String& fallback) {
  const Entry* e = handle ? findEntry(handle, key) : nullptr;
  return e && e->type == 'S' ? String(reinterpret_cast<const char*>(e->bytes.data())) : fallback;
}
size_t Preferences::getString(const char* key, char* v, size_t max) {
  size_t n = max;
  return handle && nvs_get_str(handle, key, v, &n) == ESP_OK ? n : 0;
}
