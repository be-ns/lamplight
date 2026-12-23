#include <HalStorage.h>
#include <gtest/gtest.h>

#include <fstream>
#include <string>
#include <vector>

#include "Epub.h"
#include "ZipFile.h"
#include "test/ScopedTempDir.h"
#include "util/BookProgress.h"

// Reads progress.bin and book.bin as the reader writes them.
class BookPositions : public testing::Test {
 protected:
  void SetUp() override {
    fake::cacheFolder = folder.path().string();
    std::ofstream(book) << "book";
    std::ofstream(pages) << "book";
    zipEntrySizes = {{"a.xhtml", 1000}, {"b.xhtml", 3000}, {"c.xhtml", 4000}};
    BookMetadataCache cache(fake::cacheFolder);
    ASSERT_TRUE(cache.beginWrite() && cache.beginContentOpfPass());
    for (const auto& [name, size] : zipEntrySizes) cache.createSpineEntry(name);
    ASSERT_TRUE(cache.endContentOpfPass() && cache.beginTocPass() && cache.endTocPass() && cache.endWrite());
    ASSERT_TRUE(cache.buildBookBin("book.epub", {}));
  }

  static void leaveOn(const std::vector<uint8_t>& progress) {
    std::ofstream file(fake::cacheFolder + "/progress.bin", std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(progress.data()), static_cast<std::streamsize>(progress.size()));
  }

  const ScopedTempDir folder;
  const std::string book = (folder.path() / "book.epub").string();
  const std::string pages = (folder.path() / "pages.xtc").string();
};

TEST_F(BookPositions, APageInsideTheBook) {
  leaveOn({1, 0, 4, 0, 10, 0, 7, 0, 0, 0});
  BookPosition at;
  ASSERT_TRUE(loadBookPosition(book, at));
  EXPECT_FLOAT_EQ(at.progress, (1000 + 3000 * 0.5f) / 8000);
  EXPECT_EQ(at.textBytes, 8000u);
  EXPECT_FALSE(at.firstPage);
  EXPECT_FALSE(at.pastEnd);
  EXPECT_EQ(at.files, 3);
  EXPECT_EQ(at.file, 1);
  EXPECT_EQ(at.page, 4);
  EXPECT_EQ(at.pages, 10);
  EXPECT_EQ(at.before, 1000u);
  EXPECT_EQ(at.through, 4000u);
  EXPECT_EQ(loadBookProgress(book), 31);
}

TEST_F(BookPositions, TheLastPageIsNotTheEnd) {
  leaveOn({2, 0, 9, 0, 10, 0});
  BookPosition at;
  ASSERT_TRUE(loadBookPosition(book, at));
  EXPECT_FALSE(at.pastEnd);
  EXPECT_EQ(loadBookProgress(book), 99);
  leaveOn({3, 0, 0, 0, 0, 0});
  ASSERT_TRUE(loadBookPosition(book, at));
  EXPECT_TRUE(at.pastEnd);
  EXPECT_EQ(loadBookProgress(book), 100);
}

TEST_F(BookPositions, WithoutAPageCountOnlyTheFileIsKnown) {
  for (const auto& progress : std::vector<std::vector<uint8_t>>{{1, 0, 4, 0}, {1, 0, 255, 255, 10, 0}}) {
    leaveOn(progress);
    BookPosition at;
    ASSERT_TRUE(loadBookPosition(book, at));
    EXPECT_EQ(at.pages, 0);
    EXPECT_FLOAT_EQ(at.progress, 0.125f);
  }
}

TEST_F(BookPositions, PageImages) {
  leaveOn({3, 0, 0, 0});
  BookPosition at;
  ASSERT_TRUE(loadBookPosition(pages, at));
  EXPECT_EQ(at.textBytes, 0u);
  EXPECT_EQ(at.files, 1);
  EXPECT_EQ(at.page, 3);
  EXPECT_EQ(at.pages, 10);
  EXPECT_EQ(at.through, 10u);
  EXPECT_EQ(loadBookProgress(pages), 40);
  leaveOn({10, 0, 0, 0});
  ASSERT_TRUE(loadBookPosition(pages, at));
  EXPECT_TRUE(at.pastEnd);
}

TEST_F(BookPositions, DamagedOrMissing) {
  BookPosition at;
  EXPECT_FALSE(loadBookPosition(book, at));
  leaveOn({1, 0, 4});
  EXPECT_FALSE(loadBookPosition(book, at));
  leaveOn({4, 0, 0, 0, 0, 0});
  EXPECT_FALSE(loadBookPosition(book, at));
  EXPECT_EQ(loadBookProgress(book), -1);
}
