#pragma once

#include <cstddef>
#include <string>

struct Txt {
  static bool isTxtOrMd(const std::string& path) { return path.ends_with(".txt"); }
  static bool validateCache(const std::string&, const std::string&, size_t) { return true; }
};
