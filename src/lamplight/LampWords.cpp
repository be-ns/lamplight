#include "LampWords.h"

#if LAMPLIGHT

#include <I18n.h>

#include <cstdio>
#include <string_view>

namespace lamplight {

namespace {
// The n-th part of a text with bars between its parts.
std::string part(std::string_view parts, int n) {
  for (; n > 0; --n) {
    const size_t bar = parts.find('|');
    if (bar == std::string_view::npos) return "";
    parts.remove_prefix(bar + 1);
  }
  return std::string(parts.substr(0, parts.find('|')));
}

void put(std::string& text, const std::string_view name, const std::string& value) {
  const size_t at = text.find(name);
  if (at != std::string::npos) text.replace(at, name.size(), value);
}
}  // namespace

std::string counted(const char* pattern, const unsigned count) {
  std::string text = pattern;
  put(text, "%u", std::to_string(count));
  return text;
}

std::string named(const char* pattern, const std::string& title) {
  std::string text = pattern;
  put(text, "%s", title);
  return text;
}

std::string placeText(const char* pattern, const size_t page, const size_t pages) {
  std::string text = pattern;
  put(text, "{page}", std::to_string(page));
  put(text, "{pages}", std::to_string(pages));
  return text;
}

std::string pageText(const size_t page, const size_t pages) {
  return pages < 2 ? "" : placeText(tr(STR_LAMP_PAGE_OF), page, pages);
}

std::string timeLeftText(const TimeLeft& left) {
  switch (left.unit) {
    case TimeLeft::Unit::Minutes:
      return left.count == 1 ? tr(STR_LAMP_MINUTE_LEFT) : counted(tr(STR_LAMP_MINUTES_LEFT), left.count);
    case TimeLeft::Unit::Hours:
      return left.count == 1 ? tr(STR_LAMP_HOUR_LEFT) : counted(tr(STR_LAMP_HOURS_LEFT), left.count);
    default:
      return tr(STR_LAMP_LAST_PAGE);
  }
}

std::string chapterLeftText(const TimeLeft& left) {
  switch (left.unit) {
    case TimeLeft::Unit::Minutes:
      return left.count == 1 ? tr(STR_LAMP_CHAPTER_MINUTE_LEFT)
                             : counted(tr(STR_LAMP_CHAPTER_MINUTES_LEFT), left.count);
    case TimeLeft::Unit::Hours:
      return left.count == 1 ? tr(STR_LAMP_CHAPTER_HOUR_LEFT) : counted(tr(STR_LAMP_CHAPTER_HOURS_LEFT), left.count);
    default:
      return tr(STR_LAMP_CHAPTER_LAST_PAGE);
  }
}

Length lengthOf(const TimeLeft& left) {
  if (left.unit == TimeLeft::Unit::Hours) {
    return {std::to_string(left.count), left.count == 1 ? tr(STR_LAMP_HOUR) : tr(STR_LAMP_HOURS)};
  }
  return {std::to_string(left.unit == TimeLeft::Unit::LastPage ? 1 : left.count), tr(STR_LAMP_MIN)};
}

std::string dayText(const Day day) {
  const std::string date = dateText(day);  // 2026-12-24
  if (date.empty()) return "";
  std::string text = tr(STR_LAMP_DATE);
  // 1970-01-01 was a Thursday.
  put(text, "{weekday}", part(tr(STR_LAMP_WEEKDAYS), (day + 4) % 7));
  put(text, "{day}", std::to_string(std::stoi(date.substr(8, 2))));
  put(text, "{month}", part(tr(STR_LAMP_MONTHS), std::stoi(date.substr(5, 2)) - 1));
  return text;
}

}  // namespace lamplight

#endif
