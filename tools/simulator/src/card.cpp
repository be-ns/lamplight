// The SD card: a FAT32 image in a sparse file behind the firmware's own SdFat.
// The host directory is copied in before the first boot and never written.
#include <Arduino.h>
#include <SdmmcBlockDevice.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <memory>

#include "sim.h"

namespace {
constexpr uint64_t CARD_SECTORS = 16ull * 1024 * 1024 * 1024 / 512;
int fd = -1;
uint64_t lastActivityUs = 0;

// About what the one data line of this board manages.
void spend(uint32_t setupUs, size_t sectors) {
  if (!sim::inTask()) {
    sim::machine->nowUs += 1000;  // SdFat makes short names unique with the time
    return;
  }
  sim::sleepUs(setupUs + sectors * 130);
  lastActivityUs = sim::nowUs();
}
}  // namespace

namespace freeink {
bool SdmmcBlockDevice::begin(const BoardConfig::SdmmcPins&) {
  _beginError = fd >= 0 ? BeginError::None : BeginError::CardNotDetected;
  _readError = false;
  if (sim::inTask()) sim::sleepUs(60000);
  return fd >= 0;
}
void SdmmcBlockDevice::end() {}
bool SdmmcBlockDevice::readSectors(Sector_t sector, uint8_t* dst, size_t ns) {
  spend(120, ns);
  const ssize_t want = static_cast<ssize_t>(ns * kSectorSize);
  if (pread(fd, dst, want, static_cast<off_t>(sector) * kSectorSize) == want) return true;
  _readError = true;
  return false;
}
bool SdmmcBlockDevice::writeSectors(Sector_t sector, const uint8_t* src, size_t ns) {
  spend(600, ns);
  const ssize_t want = static_cast<ssize_t>(ns * kSectorSize);
  return pwrite(fd, src, want, static_cast<off_t>(sector) * kSectorSize) == want;
}
Sector_t SdmmcBlockDevice::sectorCount() { return CARD_SECTORS; }
}  // namespace freeink

namespace sim {
namespace {

struct Volume {
  freeink::SdmmcBlockDevice device;
  FsVolume fs;
  bool mount() { return device.begin(BoardConfig::ACTIVE.sdmmc) && fs.begin(&device); }
};

std::vector<std::string> listing(const std::string& dir) {
  std::vector<std::string> names;
  if (DIR* d = opendir(dir.c_str())) {
    while (const dirent* e = readdir(d)) {
      const std::string name = e->d_name;
      if (name != "." && name != "..") names.push_back(name);
    }
    closedir(d);
  }
  std::sort(names.begin(), names.end());  // the card's order must not depend on the host's
  return names;
}

void stamp(FsFile& file, const struct stat& st) {
  tm t{};
  const time_t when = st.st_mtime;
  gmtime_r(&when, &t);
  if (t.tm_year < 80) return;
  file.timestamp(T_CREATE | T_WRITE | T_ACCESS, static_cast<uint16_t>(t.tm_year + 1900),
                 static_cast<uint8_t>(t.tm_mon + 1), static_cast<uint8_t>(t.tm_mday), static_cast<uint8_t>(t.tm_hour),
                 static_cast<uint8_t>(t.tm_min), static_cast<uint8_t>(t.tm_sec));
}

bool importTree(FsVolume& fs, const std::string& host, const std::string& card) {
  for (const std::string& name : listing(host)) {
    const std::string from = host + "/" + name, to = card + "/" + name;
    struct stat st{};
    if (stat(from.c_str(), &st) != 0) continue;
    if (S_ISDIR(st.st_mode)) {
      if (!fs.mkdir(to.c_str())) {
        fprintf(stderr, "lampsim: the card cannot hold a folder named %s\n", to.c_str());
        return false;
      }
      if (!importTree(fs, from, to)) return false;
      continue;
    }
    if (!S_ISREG(st.st_mode)) continue;
    FsFile out = fs.open(to.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
    FILE* in = fopen(from.c_str(), "rb");
    bool ok = out && in;
    std::vector<uint8_t> chunk(256 * 1024);
    while (ok) {
      const size_t n = fread(chunk.data(), 1, chunk.size(), in);
      if (n == 0) break;
      ok = out.write(chunk.data(), n) == n;
    }
    if (in) fclose(in);
    if (ok) stamp(out, st);
    if (!out.close() || !ok) {
      fprintf(stderr, "lampsim: cannot copy %s to the card\n", from.c_str());
      return false;
    }
  }
  return true;
}

bool sameAsHost(FsFile& file, const std::string& host) {
  FILE* f = fopen(host.c_str(), "rb");
  if (!f) return false;
  std::vector<uint8_t> a(64 * 1024), b(64 * 1024);
  bool same = true;
  for (;;) {
    const int n = file.read(a.data(), a.size());
    const size_t m = fread(b.data(), 1, b.size(), f);
    if (n < 0 || static_cast<size_t>(n) != m || memcmp(a.data(), b.data(), m) != 0) {
      same = false;
      break;
    }
    if (m == 0) break;
  }
  fclose(f);
  file.rewind();
  return same;
}

bool exportTree(FsVolume& fs, const std::string& card, const std::string& host, const std::string& to) {
  FsFile dir = fs.open(card.empty() ? "/" : card.c_str(), O_RDONLY);
  if (!dir) return false;
  bool ok = true;
  for (FsFile file; file.openNext(&dir, O_RDONLY);) {
    char name[768];
    file.getName(name, sizeof(name));
    const std::string path = std::string("/") + name;
    if (file.isDir()) {
      file.close();
      ok = exportTree(fs, card + path, host + path, to + path) && ok;
      continue;
    }
    if (!sameAsHost(file, host + path)) {
      for (size_t i = outDirectory.size() + 1; i < to.size() + 1; ++i) {
        if (i == to.size() || to[i] == '/') mkdir(to.substr(0, i).c_str(), 0777);
      }
      FILE* out = fopen((to + path).c_str(), "wb");
      std::vector<uint8_t> chunk(64 * 1024);
      for (int n; out && (n = file.read(chunk.data(), chunk.size())) > 0;) fwrite(chunk.data(), 1, n, out);
      if (!out || fclose(out) != 0) ok = false;
    }
    file.close();
  }
  return ok;
}

}  // namespace

bool cardOpen(const std::string& image, bool fresh) {
  FILE* file = fopen(image.c_str(), fresh ? "w+b" : "r+b");
  if (!file) return false;
  fd = fileno(file);
  if (!fresh) return true;
  if (ftruncate(fd, static_cast<off_t>(CARD_SECTORS * 512)) != 0) return false;
  freeink::SdmmcBlockDevice device;
  uint8_t sector[512];
  FatFormatter formatter;
  return device.begin(BoardConfig::ACTIVE.sdmmc) && formatter.format(&device, sector);
}

bool cardImport(const std::string& directory) {
  auto volume = std::make_unique<Volume>();
  if (!volume->mount()) return false;
  return importTree(volume->fs, directory, "");
}

bool cardExportChanges(const std::string& original, const std::string& to) {
  auto volume = std::make_unique<Volume>();
  return volume->mount() && exportTree(volume->fs, "", original, to);
}

uint64_t cardLastActivityUs() { return lastActivityUs; }

}  // namespace sim
