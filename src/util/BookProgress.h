#pragma once

#include <cstdint>
#include <string>

struct BookPosition {
  float progress = 0;      // 0 to 1, measured at the end of the page
  uint32_t textBytes = 0;  // size of all chapters, 0 for page images
  bool firstPage = false;  // still on the very first page
  bool pastEnd = false;    // turned past the last page. CrossPoint saves this as soon as that page is shown
  // The page and its file. Page images count as one file with the size of its pages.
  int files = 0;
  int file = 0;
  int page = 0;
  int pages = 0;         // in this file, 0 = not known
  uint32_t before = 0;   // size of the files before this one
  uint32_t through = 0;  // and with this one
};

// Saved reading position. False when there is none. Never builds reading caches.
bool loadBookPosition(const std::string& path, BookPosition& position);
#if LAMPLIGHT
// The book then opens like one that was never read. Its passages and bookmarks stay.
void forgetBookPosition(const std::string& path);
#endif
// Saved reading percentage, or -1 when unavailable. Never builds reading caches.
int loadBookProgress(const std::string& path);
