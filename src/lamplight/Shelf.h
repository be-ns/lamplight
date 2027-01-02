#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

// The rules of the shelf, without hardware: what a piece is worth calling, how long
// it still takes, and what comes next. docs/lamplight/spec.md, "Objects".
namespace lamplight {

// Dates are whole local days since 1970-01-01. 0 = not known, or the clock is not set.
using Day = int32_t;

enum class PieceState : uint8_t { Shelf, New, Reading, Finished, Dropped };

struct PieceFacts {
  bool finished = false;
  bool dropped = false;
  bool started = false;  // a body page was shown
  bool isNew = false;    // in the newest issue, or sent by the reader
  Day added = 0;
};

constexpr Day NEW_FOR = 30;

constexpr PieceState stateOf(const PieceFacts& facts, const Day today) {
  if (facts.dropped) return PieceState::Dropped;
  if (facts.finished) return PieceState::Finished;
  if (facts.started) return PieceState::Reading;
  if (!facts.isNew) return PieceState::Shelf;
  // Without a clock or a date nothing grows old.
  if (today > 0 && facts.added > 0 && today - facts.added > NEW_FOR) return PieceState::Shelf;
  return PieceState::New;
}

constexpr bool isUnread(const PieceState state) { return state == PieceState::New || state == PieceState::Shelf; }

// Time left

constexpr uint16_t START_PACE = 230;  // words a minute

// EPUB text without a word count: markup and spaces included, 1650 bytes are a minute's reading.
constexpr uint32_t wordsInBytes(const uint32_t bytes) {
  return static_cast<uint32_t>(static_cast<uint64_t>(bytes) * START_PACE / 1650);
}

// The same for chapters that are still packed. Two novels from Standard Ebooks pack to
// 0.41 of their size (measured).
constexpr uint32_t wordsInPackedBytes(const uint32_t bytes) {
  return static_cast<uint32_t>(static_cast<uint64_t>(bytes) * START_PACE * 100 / (1650 * 41));
}

struct TimeLeft {
  enum class Unit : uint8_t { LastPage, Minutes, Hours };
  Unit unit = Unit::LastPage;
  uint16_t count = 0;
  bool operator==(const TimeLeft&) const = default;
};

// Minutes are rounded up, as press prints them on an opener.
constexpr TimeLeft timeFor(const uint32_t words, const uint16_t pace) {
  const uint32_t perMinute = std::max<uint16_t>(pace, 1);
  const uint32_t minutes = std::max<uint32_t>(1, words / perMinute + (words % perMinute > 0));
  if (minutes < 90) return {TimeLeft::Unit::Minutes, static_cast<uint16_t>(minutes)};
  return {TimeLeft::Unit::Hours, static_cast<uint16_t>(std::min<uint32_t>(9999, minutes / 60 + (minutes % 60 >= 30)))};
}

// The reader's own pace, from the last sittings of three minutes or more.
struct Pace {
  static constexpr size_t KEPT = 15;
  static constexpr size_t NEEDED = 5;
  std::vector<uint16_t> samples;  // words a minute, oldest first

  // True when the sitting counted.
  bool add(const uint32_t words, const uint32_t seconds) {
    if (seconds < 180 || words == 0) return false;
    const uint64_t perMinute = static_cast<uint64_t>(words) * 60 / seconds;
    if (samples.size() == KEPT) samples.erase(samples.begin());
    samples.push_back(static_cast<uint16_t>(std::min<uint64_t>(perMinute, UINT16_MAX)));
    return true;
  }

  uint16_t wordsPerMinute() const {
    if (samples.size() < NEEDED) return START_PACE;
    std::vector<uint16_t> sorted = samples;
    const auto middle = sorted.begin() + static_cast<std::ptrdiff_t>(sorted.size() / 2);
    std::nth_element(sorted.begin(), middle, sorted.end());
    return std::clamp<uint16_t>(*middle, 120, 500);
  }
};

// Next: what the reader chose, and what they said not to offer now. Pieces are named by path.

struct NextList {
  static constexpr size_t HOLDS = 5;
  static constexpr size_t SHOWN = 3;
  static constexpr size_t MAX_SNOOZED = 50;
  static constexpr Day SNOOZE = 7;

  struct Snoozed {
    std::string path;
    Day until = 0;  // 0 = the clock was not set; counted from the day it is
  };

  std::vector<std::string> chosen;  // first is next
  std::vector<Snoozed> snoozed;

  // "Read next": the end of the list. Returns the path that had to move out, or nothing.
  std::string add(const std::string& path) {
    if (std::find(chosen.begin(), chosen.end(), path) != chosen.end()) return "";
    remove(path);
    std::string movedOut;
    if (chosen.size() == HOLDS) {
      movedOut = std::move(chosen.back());
      chosen.pop_back();
    }
    chosen.push_back(path);
    return movedOut;
  }

  void moveToTop(const std::string& path) { moveTo(path, 0); }

  void moveTo(const std::string& path, const size_t index) {
    remove(path);
    if (chosen.size() == HOLDS) chosen.pop_back();
    chosen.insert(chosen.begin() + static_cast<std::ptrdiff_t>(std::min(index, chosen.size())), path);
  }

  void notNow(const std::string& path, const Day today) {
    remove(path);
    if (snoozed.size() == MAX_SNOOZED) snoozed.erase(snoozed.begin());
    snoozed.push_back({path, today > 0 ? today + SNOOZE : 0});
  }

  // Finished, dropped or gone from the card. True when it was here.
  bool remove(const std::string& path) {
    const size_t before = chosen.size() + snoozed.size();
    std::erase(chosen, path);
    std::erase_if(snoozed, [&](const Snoozed& s) { return s.path == path; });
    return chosen.size() + snoozed.size() != before;
  }

  bool isSnoozed(const std::string_view path) const {
    return std::any_of(snoozed.begin(), snoozed.end(), [&](const Snoozed& s) { return s.path == path; });
  }

  // True when something changed. An `until` far ahead means the clock was wrong once.
  bool wake(const Day today) {
    if (today <= 0) return false;
    bool changed = false;
    for (Snoozed& s : snoozed) {
      if (s.until <= 0 || s.until > today + SNOOZE) {
        s.until = today + SNOOZE;
        changed = true;
      }
    }
    return std::erase_if(snoozed, [&](const Snoozed& s) { return s.until <= today; }) > 0 || changed;
  }
};

// `from` moved to `to`: a file, or a folder with everything in it. True when `path` was in it.
inline bool movePath(std::string& path, const std::string_view from, const std::string_view to) {
  if (from.empty() || !path.starts_with(from)) return false;
  if (path.size() > from.size() && path[from.size()] != '/') return false;
  path = std::string(to) + path.substr(from.size());
  return true;
}

// Fills up `next` to `count` paths: one from each list in turn, nothing twice.
inline void fillNext(std::vector<std::string>& next, const std::vector<std::vector<std::string>>& lists,
                     const size_t count) {
  size_t longest = 0;
  for (const auto& list : lists) longest = std::max(longest, list.size());
  for (size_t i = 0; i < longest; ++i) {
    for (const auto& list : lists) {
      if (next.size() >= count) return;
      if (i < list.size() && std::find(next.begin(), next.end(), list[i]) == next.end()) next.push_back(list[i]);
    }
  }
}

// Dates

// Changes every Monday, 0 without a clock. 1970-01-05 was a Monday.
constexpr int32_t weekOf(const Day today) { return today <= 0 ? 0 : (today + 3) / 7; }

// 0 when it is not a date.
constexpr Day dayOf(int year, const int month, const int day) {
  if (year < 1970 || year > 9999 || month < 1 || month > 12 || day < 1 || day > 31) return 0;
  // Days from the civil calendar, with years that start in March.
  year -= month <= 2;
  const int era = year / 400;
  const int yearOfEra = year - era * 400;
  const int dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const int dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
  return era * 146097 + dayOfEra - 719468;
}

// "2026-03-05"
constexpr Day dayFrom(const std::string_view text) {
  if (text.size() < 10 || text[4] != '-' || text[7] != '-') return 0;
  const auto number = [&](const size_t at, const size_t length) {
    int value = 0;
    for (size_t i = at; i < at + length; ++i) {
      if (text[i] < '0' || text[i] > '9') return -1;
      value = value * 10 + (text[i] - '0');
    }
    return value;
  };
  return dayOf(number(0, 4), number(5, 2), number(8, 2));
}

// Date and time as the card's file system keeps them, the date in the upper half.
constexpr Day dayFromFat(const uint32_t stamp) {
  const uint32_t date = stamp >> 16;
  return date == 0 ? 0 : dayOf(1980 + static_cast<int>(date >> 9), (date >> 5) & 15, date & 31);
}

// The inverse of dayFrom, empty for 0.
inline std::string dateText(const Day day) {
  if (day <= 0) return "";
  const int shifted = day + 719468;
  const int era = shifted / 146097;
  const int dayOfEra = shifted - era * 146097;
  const int yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
  const int dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
  const int shiftedMonth = (5 * dayOfYear + 2) / 153;
  const int month = shiftedMonth + (shiftedMonth < 10 ? 3 : -9);
  char text[40];
  snprintf(text, sizeof(text), "%04d-%02d-%02d", (yearOfEra + era * 400 + (month <= 2)) % 10000, month,
           dayOfYear - (153 * shiftedMonth + 2) / 5 + 1);
  return text;
}

}  // namespace lamplight
