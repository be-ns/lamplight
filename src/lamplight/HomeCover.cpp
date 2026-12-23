#include "HomeCover.h"

#if LAMPLIGHT

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Xtc.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>

#include "activities/RenderLock.h"

namespace {
constexpr char CACHE[] = "/.crosspoint";
constexpr uint32_t STACK_BYTES = 12 * 1024;

// A damaged cover is tried once, until the next start.
std::string failed;

std::string fileFor(const std::string& path) {
  if (FsHelpers::hasXtcExtension(path)) {
    const auto xtc = makeUniqueNoThrow<Xtc>(path, CACHE);
    return xtc ? xtc->getThumbBmpPath(HomeCover::HEIGHT) : "";
  }
  const auto epub = makeUniqueNoThrow<Epub>(path, CACHE);
  return epub ? epub->getThumbBmpPath(HomeCover::HEIGHT) : "";
}

// Leaves an empty file when the book has no cover.
void make(const std::string& path) {
  if (FsHelpers::hasXtcExtension(path)) {
    const auto xtc = makeUniqueNoThrow<Xtc>(path, CACHE);
    if (xtc && xtc->load()) xtc->generateThumbBmp(HomeCover::HEIGHT);
    return;
  }
  const auto epub = makeUniqueNoThrow<Epub>(path, CACHE);
  if (epub) epub->generateThumbBmpFromSource(HomeCover::HEIGHT);
}
}  // namespace

void HomeCover::run(void* arg) {
  Job& job = *static_cast<Job*>(arg);
  const unsigned long started = millis();
  make(job.path);
  LOG_INF("LAMP", "Cover for Home: %lu ms, %u bytes of stack left", millis() - started,
          static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
  job.done.store(true, std::memory_order_release);  // from here on the job may be gone
  vTaskDelete(nullptr);
}

void HomeCover::find(const std::string& path) {
  if (path == book) return;
  wait();
  std::string found = path.empty() ? "" : fileFor(path);
  {
    RenderLock lock;
    book = path;
    file = std::move(found);
    width = height = 0;
  }
  if (file.empty() || path == failed || Storage.exists(file.c_str())) return;
  job = makeUniqueNoThrow<Job>();
  if (!job) {
    LOG_ERR("LAMP", "OOM: cover for Home");
    return;
  }
  job->path = path;
  // Priority 0: a touch and the drawing of Home come first.
  if (xTaskCreate(&run, "LampCover", STACK_BYTES, job.get(), 0, nullptr) != pdPASS) {
    LOG_ERR("LAMP", "No task for the cover on Home");
    job.reset();
  }
}

bool HomeCover::made() {
  if (!job || !job->done.load(std::memory_order_acquire)) return false;
  if (!Storage.exists(file.c_str())) failed = book;
  job.reset();
  return true;
}

void HomeCover::wait() {
  while (job && !made()) vTaskDelay(pdMS_TO_TICKS(10));
}

void HomeCover::look() {
  width = height = 0;
  HalFile bmp;
  if (making() || file.empty() || !Storage.exists(file.c_str())) return;
  if (!Storage.openFileForRead("LAMP", file, bmp) || bmp.size() == 0) return;
  Bitmap bitmap(bmp);
  if (bitmap.parseHeaders() != BmpReaderError::Ok) return;
  width = bitmap.getWidth();
  height = bitmap.getHeight();
}

void HomeCover::draw(GfxRenderer& renderer, const int middle, const int top, const int room) const {
  HalFile bmp;
  if (!Storage.openFileForRead("LAMP", file, bmp)) return;
  Bitmap bitmap(bmp);
  if (bitmap.parseHeaders() != BmpReaderError::Ok) return;
  // An unusually tall or wide cover loses its edges.
  const int shownWidth = std::min(width, room);
  const int shownHeight = std::min(height, HEIGHT);
  const int left = middle - shownWidth / 2;
  const auto clip = renderer.getClipRect();
  renderer.setClipRect(left, top, shownWidth, shownHeight);
  renderer.drawBitmap1Bit(bitmap, middle - width / 2, top - (height - shownHeight) / 2, 0, 0);
  renderer.setClipRect(clip[0], clip[1], clip[2], clip[3]);
  // A thin edge, for covers that are white.
  renderer.drawRect(left - 1, top - 1, shownWidth + 2, shownHeight + 2);
}

#endif
