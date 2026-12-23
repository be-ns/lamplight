#include <gtest/gtest.h>

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "lamplight/FontFile.h"

namespace {
std::vector<uint8_t> font(const std::string& name) {
  std::ifstream file(std::string(FONT_DIR) + "/" + name, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}
bool isWhole(const std::vector<uint8_t>& bytes) { return lamplight::isWholeFont(bytes.data(), bytes.size()); }
}  // namespace

TEST(FontFile, WholeFontsAreAccepted) {
  for (const char* name : {"NotoSans/NotoSans-Regular.ttf", "OpenDyslexic/OpenDyslexic-Regular.otf"}) {
    ASSERT_FALSE(font(name).empty()) << name;
    EXPECT_TRUE(isWhole(font(name))) << name;
  }
}

TEST(FontFile, AFileCutShortIsNotWhole) {
  const auto whole = font("NotoSans/NotoSans-Regular.ttf");
  // Up to three bytes of padding may follow the last table.
  for (const size_t length : {size_t{0}, size_t{3}, size_t{12}, size_t{100}, whole.size() / 3, whole.size() - 4}) {
    EXPECT_FALSE(isWhole({whole.begin(), whole.begin() + static_cast<ptrdiff_t>(length)})) << length;
  }
}

TEST(FontFile, OtherBytesAreNotWhole) {
  auto bytes = font("NotoSans/NotoSans-Regular.ttf");
  // What a copy that stopped can leave behind: the full length, without the end of the text.
  std::fill(bytes.begin() + static_cast<ptrdiff_t>(bytes.size() / 2), bytes.end(), uint8_t{0});
  EXPECT_FALSE(isWhole(bytes));
  EXPECT_FALSE(isWhole(std::vector<uint8_t>(2000, 'j')));
}
