#pragma once

#if LAMPLIGHT

#include <ArduinoJson.h>

namespace lamplight {

// Keeps a document's strings and nodes in PSRAM: catalogs are larger than the
// free internal heap. JsonDocument doc(psramJson());
ArduinoJson::Allocator* psramJson();

enum class JsonRead : uint8_t {
  Ok,
  Missing,
  Damaged,  // the file is there and is not what it should be
  Failed,   // no memory or no card: says nothing about the file, so never replace it
};

JsonRead readJson(const char* path, JsonDocument& doc, size_t maxBytes);
// For files in /.crosspoint/lamplight. Temp file, then rename: a power cut leaves the
// old file or the new one.
bool writeJson(const char* path, const JsonDocument& doc);
// Renames a damaged file to <path>.bad, for a look later.
void setAside(const char* path);

}  // namespace lamplight

#endif
