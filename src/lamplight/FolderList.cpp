#include "FolderList.h"

#if LAMPLIGHT

#include <HalStorage.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstring>

namespace lamplight {
namespace {

constexpr size_t MAX_BOOKS = 2000;
constexpr size_t MAX_FOLDERS = 200;
// A damaged card can hold a folder that contains itself.
constexpr int MAX_DEPTH = 4;
constexpr size_t NAME_BYTES = 512;

}  // namespace

FolderList::FolderList(const Source& source) : folder(source.folder) {
  const auto name = makeUniqueNoThrow<char[]>(NAME_BYTES);
  if (!name) {
    LOG_ERR("LAMP", "OOM: folder list");
    return;
  }
  // Folders still to read, relative to the source.
  std::vector<std::string> pending = {""};
  for (size_t at = 0; at < pending.size(); ++at) {
    const std::string below = pending[at];
    HalFile dir = Storage.open((below.empty() ? folder : folder + "/" + below).c_str());
    if (!dir || !dir.isDirectory()) continue;
    while (entries.size() < MAX_BOOKS) {
      HalFile file = dir.openNextFile();
      if (!file) break;
      if (file.getName(name.get(), NAME_BYTES) == 0 || name[0] == '.') continue;
      const std::string path = below.empty() ? std::string(name.get()) : below + "/" + name.get();
      if (file.isDirectory()) {
        const auto depth = std::count(path.begin(), path.end(), '/') + 1;
        if (depth < MAX_DEPTH && pending.size() < MAX_FOLDERS) pending.push_back(path);
      } else if (library::isLibraryBookFile(folder + "/" + path)) {
        entries.push_back({static_cast<uint32_t>(names.size()), file.modificationTime()});
        names.append(path).push_back('\0');
      }
    }
  }
  std::sort(entries.begin(), entries.end(), [this](const Entry& a, const Entry& b) {
    if (a.stamp != b.stamp) return a.stamp > b.stamp;
    return strcmp(names.c_str() + a.name, names.c_str() + b.name) < 0;
  });
}

std::string FolderList::pathOf(const size_t index) const {
  return folder + "/" + (names.c_str() + entries[index].name);
}

}  // namespace lamplight

#endif
