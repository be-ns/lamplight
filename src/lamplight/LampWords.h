#pragma once

#if LAMPLIGHT

#include <string>

#include "Shelf.h"

// Numbers and dates as the screens say them, in the language of the reader.
namespace lamplight {

std::string timeLeftText(const TimeLeft& left);     // 16 minutes left, 3 hours left, last page
std::string chapterLeftText(const TimeLeft& left);  // the same, in this chapter

// A length in two parts: the number, and the unit below it.
struct Length {
  std::string number;
  std::string unit;
};
Length lengthOf(const TimeLeft& left);

std::string dayText(Day day);  // Thursday 24 December, or nothing without a clock

// "Step {page} of {pages}" and the like.
std::string placeText(const char* pattern, size_t page, size_t pages);
std::string pageText(size_t page, size_t pages);  // 2 of 3, counted from 1; nothing for a single page

// One number in a translated sentence that holds "%u".
std::string counted(const char* pattern, unsigned count);
// A title in one that holds "%s".
std::string named(const char* pattern, const std::string& title);

}  // namespace lamplight

#endif
