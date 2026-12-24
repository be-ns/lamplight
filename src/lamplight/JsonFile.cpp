#include "JsonFile.h"

#if LAMPLIGHT

#include <HalMemory.h>
#include <HalStorage.h>
#include <LampSaves.h>
#include <Logging.h>
#include <esp_heap_caps.h>

#include <string>

namespace lamplight {
namespace {

class PsramAllocator final : public ArduinoJson::Allocator {
 public:
  void* allocate(const size_t size) override { return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void deallocate(void* block) override { heap_caps_free(block); }
  void* reallocate(void* block, const size_t size) override {
    return heap_caps_realloc(block, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
};

}  // namespace

ArduinoJson::Allocator* psramJson() {
  static PsramAllocator allocator;
  return &allocator;
}

JsonRead readJson(const char* path, JsonDocument& doc, const size_t maxBytes) {
  if (!Storage.exists(path)) {
    // replaceFile() moves the old file aside first. Without power right after that, it is still there.
    const std::string old = std::string(path) + ".bak";
    if (!Storage.exists(old.c_str())) return JsonRead::Missing;
    if (!Storage.rename(old.c_str(), path)) return JsonRead::Failed;
  }
  HalFile file;
  if (!Storage.openFileForRead("LAMP", path, file)) return JsonRead::Failed;
  const uint64_t size = file.fileSize64();
  if (size == 0 || size > maxBytes) {
    LOG_ERR("LAMP", "%s has %llu bytes", path, static_cast<unsigned long long>(size));
    return JsonRead::Damaged;
  }
  const HalMemory::PsramBuffer bytes = HalMemory::allocatePsram(static_cast<size_t>(size));
  if (!bytes) {
    LOG_ERR("LAMP", "OOM: %s", path);
    return JsonRead::Failed;
  }
  if (file.read(bytes.get(), static_cast<size_t>(size)) != static_cast<int>(size)) return JsonRead::Failed;
  const DeserializationError error =
      deserializeJson(doc, reinterpret_cast<const char*>(bytes.get()), static_cast<size_t>(size));
  if (!error) return doc.is<JsonObject>() ? JsonRead::Ok : JsonRead::Damaged;
  LOG_ERR("LAMP", "%s: %s", path, error.c_str());
  return error == DeserializationError::NoMemory ? JsonRead::Failed : JsonRead::Damaged;
}

bool writeJson(const char* path, const JsonDocument& doc) {
  if (doc.overflowed()) {
    LOG_ERR("LAMP", "OOM: not writing %s", path);
    return false;
  }
  const size_t size = measureJson(doc);
  const HalMemory::PsramBuffer bytes = HalMemory::allocatePsram(size + 1);
  if (!bytes || serializeJson(doc, reinterpret_cast<char*>(bytes.get()), size + 1) != size) {
    LOG_ERR("LAMP", "OOM: not writing %s", path);
    return false;
  }
  Storage.mkdir("/.crosspoint/lamplight");
  const std::string temp = std::string(path) + ".tmp";
  {
    HalFile file;
    if (!Storage.openFileForWrite("LAMP", temp, file)) return saves::report(false);
    if (file.write(bytes.get(), size) != size) {
      LOG_ERR("LAMP", "Short write: %s", temp.c_str());
      return saves::report(false);
    }
    file.flush();
  }
  if (Storage.replaceFile(temp.c_str(), path)) return saves::report(true);
  LOG_ERR("LAMP", "Could not replace %s", path);
  return saves::report(false);
}

void setAside(const char* path) {
  const std::string bad = std::string(path) + ".bad";
  Storage.remove(bad.c_str());
  Storage.rename(path, bad.c_str());
}

}  // namespace lamplight

#endif
