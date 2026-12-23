#pragma once

#include <cstdint>
#include <string>
#include <string_view>

// Every book holds one chapter of 6000 packed bytes.
class ZipFile {
 public:
  explicit ZipFile(const std::string&) {}
  template <typename F>
  bool enumerateFileEntries(F&& callback) {
    callback(std::string_view("OEBPS/one.xhtml"), uint32_t{0}, uint32_t{6000});
    callback(std::string_view("OEBPS/cover.jpg"), uint32_t{0}, uint32_t{900000});
    return true;
  }
};
