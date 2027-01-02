#include "BookProgress.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Txt.h>
#include <Xtc.h>

#include <algorithm>

namespace {
uint32_t readLe32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
}  // namespace

bool loadBookPosition(const std::string& path, BookPosition& position) {
  uint8_t data[10]{};
  if (FsHelpers::hasReflowableBookExtension(path)) {
    const auto cache = Epub::findCachePath(path, "/.crosspoint");
    HalFile file;
    if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("HOME", cache + "/progress.bin", file)) return false;
    const auto size = file.size();
    if ((size != 4 && size != 6 && size != 10) || file.read(data, size) != static_cast<int>(size)) return false;
    file.close();
    const uint16_t spine = data[0] | (data[1] << 8);
    const int page = data[2] | (data[3] << 8);
    const int total = size >= 6 ? data[4] | (data[5] << 8) : 0;
    uint32_t before, through, bookSize, first;
    uint16_t spineCount = 0;
    if (!BookMetadataCache::readProgressSizes(cache, spine, before, through, bookSize, first, &spineCount))
      return false;
    if (Txt::isTxtOrMd(path) && !Txt::validateCache(path, cache, first)) return false;
    // Measured at the page end, like the reader. Only the end-of-book position (spine == count) reads 100%.
    const bool pageKnown = total > 0 && page != UINT16_MAX;
    const float fraction = pageKnown ? std::clamp(float(page + 1) / total, 0.0f, 1.0f) : 0;
    const float progress = (float(before) + fraction * float(through - before)) / float(bookSize);
    const bool pastEnd = spine == spineCount;
    position = {.progress = pastEnd ? 1.0f : std::clamp(progress, 0.0f, 0.99f),
                .textBytes = bookSize,
                .firstPage = spine == 0 && page == 0,
                .pastEnd = pastEnd,
                .files = spineCount,
                .file = spine,
                .page = page,
                .pages = pageKnown ? total : 0,
                .before = before,
                .through = through};
    return true;
  }
  if (FsHelpers::hasXtcExtension(path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(path, "/.crosspoint");
    if (!xtc) {
      LOG_ERR("HOME", "OOM: XTC progress metadata");
      return false;
    }
    HalFile file;
    if (!Storage.openFileForRead("HOME", xtc->getCachePath() + "/progress.bin", file) || file.read(data, 4) != 4)
      return false;
    file.close();
    if (!xtc->load()) return false;
    const uint32_t page = readLe32(data);
    const uint32_t pages = xtc->getPageCount();
    if (pages == 0) return false;
    const bool pastEnd = page >= pages;
    position = {.progress = pastEnd ? 1.0f : float(xtc->calculateProgress(page)) / 100,
                .firstPage = page == 0,
                .pastEnd = pastEnd,
                .files = 1,
                .page = int(page),
                .pages = int(pages),
                .through = pages};
    return true;
  }
  return false;
}

#if LAMPLIGHT
void forgetBookPosition(const std::string& path) {
  std::string folder;
  if (FsHelpers::hasReflowableBookExtension(path)) {
    folder = Epub::findCachePath(path, "/.crosspoint");
  } else if (FsHelpers::hasXtcExtension(path)) {
    folder = Xtc(path, "/.crosspoint").getCachePath();
  }
  if (!folder.empty() && !Storage.remove((folder + "/progress.bin").c_str())) {
    LOG_ERR("HOME", "Could not forget the place in %s", path.c_str());
  }
}
#endif

int loadBookProgress(const std::string& path) {
  BookPosition position;
  if (!loadBookPosition(path, position)) return -1;
  return static_cast<int>(position.progress * 100 + 0.5f);
}
