#pragma once

#if LAMPLIGHT

#include <EpdFontFamily.h>
#include <HalMemory.h>
#include <Print.h>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace lamplight {

// A mark in the text of a chapter, and the note it points to.
struct Note {
  std::string href;       // as the book has it
  std::string label;      // the book's own mark
  int file;               // the spine index of the file that holds the note
  std::string anchor;     // and its id there
  std::string mark;       // a dagger, a double dagger, then numbers. Empty if the book has no such note
  std::string_view text;  // see forEachRun. Empty if the note can't be set at the foot of a page
  bool aside = false;     // the note is an <aside> of this chapter, after its mark
  bool shown = false;     // it was set at the foot of a page
};

// Numbers are raised. Daggers have their place in the letter already.
inline EpdFontFamily::Style markStyle(const Note& note) {
  return note.mark[0] >= '0' && note.mark[0] <= '9' ? EpdFontFamily::SUP : EpdFontFamily::REGULAR;
}

// The notes of one chapter, read before its pages are made so that a page can keep room for them.
class Notes {
 public:
  struct Book {
    int chapter;
    std::function<int(const std::string& href)> fileOf;  // the spine index, or -1
    std::function<void(int file, Print& out)> read;      // the sink refuses more once it has enough
  };

  void read(const Book& book);
  Note* find(const char* href);
  // For the <aside> with this id: is it a note, and was it set at the foot of a page, so that it needn't come again?
  bool isAside(const char* id) const { return asideWith(id) != nullptr; }
  bool wasShown(const char* id) const { return asideWith(id)->shown; }

 private:
  friend class NoteScanner;
  static constexpr size_t MOST_NOTES = 200;
  static constexpr size_t TEXT_ROOM = 64 * 1024;

  const Note* asideWith(const char* id) const;

  std::vector<Note> notes;
  HalMemory::PsramBuffer letters;  // of all notes
  size_t lettersUsed = 0;
};

// Calls onRun(text, style, startsLine) for each piece of a note's text in one style.
template <typename OnRun>
void forEachRun(const std::string_view text, const OnRun& onRun) {
  auto style = EpdFontFamily::REGULAR;
  bool startsLine = true;
  size_t from = 0;
  for (size_t i = 0; i <= text.size(); ++i) {
    const char c = i < text.size() ? text[i] : '\n';
    if (c != '\n' && c != '\x01') continue;
    if (i > from) {
      onRun(text.substr(from, i - from), style, startsLine);
      startsLine = false;
    }
    if (c == '\n') {
      startsLine = true;
    } else if (i + 1 < text.size()) {
      style = static_cast<EpdFontFamily::Style>(text[++i] - '@');
    }
    from = i + 1;
  }
}

}  // namespace lamplight

#endif
