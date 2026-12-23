#include "LampNotes.h"

#if LAMPLIGHT

#include <Logging.h>
#include <Utf8.h>
#include <XmlParserUtils.h>
#include <expat.h>

#include <algorithm>
#include <cstring>

#include "VisibleTextUtils.h"

namespace lamplight {
namespace {

constexpr size_t LONGEST_NOTE = 900;  // bytes. No longer note fits below its mark

bool oneOf(const char* name, const std::initializer_list<const char*> names) {
  return std::any_of(names.begin(), names.end(), [name](const char* one) { return strcmp(name, one) == 0; });
}

bool isBlock(const char* name) {
  return oneOf(name, {"p",      "li", "div", "aside", "section", "article",    "body",   "ol",         "ul",
                      "dl",     "dt", "dd",  "td",    "th",      "blockquote", "figure", "figcaption", "header",
                      "footer", "h1", "h2",  "h3",    "h4",      "h5",         "h6"});
}

// Its end is the end of a note that starts in it. After a paragraph the note can go on.
bool isHolder(const char* name) { return oneOf(name, {"li", "div", "aside", "section", "dd", "td"}); }

// What a few lines at the foot of the page can't show.
bool isLarge(const char* name) {
  return oneOf(name, {"img", "svg", "math", "table", "ul", "ol", "dl", "pre", "blockquote", "hr", "video", "audio",
                      "h1", "h2", "h3", "h4", "h5", "h6"});
}

const char* attribute(const XML_Char** atts, const char* name) {
  for (int i = 0; atts[i]; i += 2) {
    if (strcmp(atts[i], name) == 0) return atts[i + 1];
  }
  return "";
}

// True if the type or the role of an element has this word, such as "noteref" or "footnote".
bool isTyped(const XML_Char** atts, const char* word) {
  return strstr(attribute(atts, "epub:type"), word) || strstr(attribute(atts, "role"), word);
}

bool isSpace(const char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; }

template <typename IsOne>
bool anyOf(const std::string& text, const IsOne& isOne) {
  const auto* at = reinterpret_cast<const unsigned char*>(text.c_str());
  while (const uint32_t cp = utf8NextCodepoint(&at)) {
    if (isOne(cp)) return true;
  }
  return false;
}

// False for arrows and other signs.
bool hasLetters(const std::string& text) {
  return anyOf(text, [](const uint32_t cp) {
    return cp < 0x80 ? isalnum(static_cast<int>(cp)) != 0 : !(cp >= 0x2000 && cp < 0x2C00) && (cp & 0xFFF0) != 0xFE00;
  });
}

// A mark without its brackets and spaces.
std::string bare(std::string_view mark) {
  while (!mark.empty() && (isSpace(mark.front()) || strchr("[(", mark.front()))) mark.remove_prefix(1);
  while (!mark.empty() && (isSpace(mark.back()) || strchr("])", mark.back()))) mark.remove_suffix(1);
  return std::string(mark);
}

// Asterisks, daggers and numbers that are raised already.
bool isSign(const std::string& mark) {
  return !mark.empty() && !anyOf(mark, [](const uint32_t cp) {
    return cp != '*' && cp != '#' && cp != 0xA7 && cp != 0xB6 && cp != 0x2016 && cp != 0x2020 && cp != 0x2021 &&
           cp != 0xB9 && cp != 0xB2 && cp != 0xB3 && (cp < 0x2070 || cp > 0x2079);
  });
}

// A sign, a number, or a letter or two. Words stay words.
bool isMark(const std::string& mark) {
  const auto digit = [](const char c) { return c >= '0' && c <= '9'; };
  const auto letter = [](const char c) { return isalpha(static_cast<unsigned char>(c)) != 0; };
  return isSign(mark) || (!mark.empty() && mark.size() <= 5 && mark.find_first_not_of("ivxl") == std::string::npos) ||
         (!mark.empty() && mark.size() <= 3 && std::all_of(mark.begin(), mark.end(), digit)) ||
         (!mark.empty() && mark.size() <= 2 && std::all_of(mark.begin(), mark.end(), letter));
}

}  // namespace

// Reads one file of the book: the marks if it is the chapter, and in any file the notes that marks point to.
class NoteScanner final : public Print {
 public:
  NoteScanner(Notes& notes, const Notes::Book& book, const int file) : all(notes), book(book), file(file) {
    parser = XML_ParserCreate(nullptr);
    if (!parser) {
      LOG_ERR("NOTE", "OOM: XML parser");
      return;
    }
    XML_SetUserData(parser, this);
    XML_SetElementHandler(
        parser, [](void* self, const XML_Char* name, const XML_Char** atts) { of(self).open(name, atts); },
        [](void* self, const XML_Char* name) { of(self).close(name); });
    XML_SetCharacterDataHandler(
        parser, [](void* self, const XML_Char* s, const int len) { of(self).read({s, static_cast<size_t>(len)}); });
    XML_SetDefaultHandlerExpand(parser, [](void* self, const XML_Char* s, const int len) {
      of(self).read(VisibleTextUtils::entityText(s, len));
    });
  }
  ~NoteScanner() override { destroyXmlParser(parser); }

  size_t write(const uint8_t byte) override { return write(&byte, 1); }
  size_t write(const uint8_t* data, const size_t size) override {
    if (!parser || enough()) return 0;
    return XML_Parse(parser, reinterpret_cast<const char*>(data), static_cast<int>(size), XML_FALSE) == XML_STATUS_OK
               ? size
               : 0;
  }

 private:
  static NoteScanner& of(void* self) { return *static_cast<NoteScanner*>(self); }

  // A chapter is read to its end, because any line can have one more mark.
  bool enough() const {
    return file != book.chapter && target < 0 &&
           std::none_of(all.notes.begin(), all.notes.end(), [this](const Note& note) { return isWanted(note); });
  }
  bool isWanted(const Note& note) const { return note.file == file && note.mark.empty(); }

  void open(const char* name, const XML_Char** atts) {
    scope.enterElement(name);
    ++depth;
    if (!scope.counts()) return;
    const char* id = attribute(atts, "id");
    if (isBlock(name)) {
      blocks.push_back({depth, isHolder(name)});
      textInBlock = false;
    }
    if (target >= 0 && id[0] != '\0' && (after || isWantedId(id))) finish(true);
    if (target >= 0 && !after) goOn(name);
    if (target < 0 && id[0] != '\0') start(name, atts, id);
    if (strcmp(name, "sup") == 0) raised = true;
    if (strcmp(name, "a") == 0) openLink(atts);
  }

  void close(const char* name) {
    const bool counted = scope.counts();
    scope.leaveElement(name);
    if (counted) {
      if (link.depth == depth) closeLink();
      if (strcmp(name, "sup") == 0) raised = false;
      if (target >= 0 && !after && styleOf(name)) setStyle(name, false);
      if (target >= 0 && !after && depth == endDepth) {
        if (endsNote) {
          finish(true);
        } else {
          after = true;  // more of the note can follow, up to the end of what this paragraph stands in
        }
      } else if (target >= 0 && after && depth < endDepth) {
        finish(true);
      }
      if (!blocks.empty() && blocks.back().depth == depth) blocks.pop_back();
    }
    --depth;
  }

  void read(const std::string_view piece) {
    if (!scope.counts() || piece.empty()) return;
    const bool words = !std::all_of(piece.begin(), piece.end(), isSpace);
    if (target >= 0 && after && words) finish(false);
    if (link.depth && link.text.size() < 16) link.text.append(piece.substr(0, 16));
    if (target >= 0 && !after) append(piece);
    if (words) {
      textInBlock = true;
      if (link.depth && raised) link.raised = true;
    }
  }

  // ---- Marks

  void openLink(const XML_Char** atts) {
    const char* href = attribute(atts, "href");
    link = {};
    link.depth = depth;
    link.href = href;
    link.typed = isTyped(atts, "noteref");
    link.back = isTyped(atts, "backlink");
    link.textBefore = textInBlock;
    link.noteLength = text.size();
  }

  void closeLink() {
    const Link done = std::move(link);
    link = {};
    if (target >= 0 && !after) {
      // The way back to the mark, or the note's own number that leads there. Not part of the note.
      if (done.back || !hasLetters(done.text) || (done.noteLength <= 2 && bare(done.text) == all.notes[target].label)) {
        text.resize(std::min(text.size(), done.noteLength));
        ownNumber = ownNumber || done.noteLength <= 2;
      }
      return;
    }
    if (file != book.chapter || all.notes.size() >= Notes::MOST_NOTES) return;
    const size_t hash = done.href.find('#');
    const std::string label = bare(done.text);
    if (hash == std::string::npos || hash + 1 == done.href.size() || !isMark(label) || done.back) return;
    const bool bracketed = label.size() < done.text.size() && strchr("[(", done.text[0]);
    // A number at the start of a paragraph is a note's own, and leads back to its mark.
    if (!done.typed && !(done.textBefore && (done.raised || bracketed || isSign(label)))) return;
    if (all.find(done.href.c_str())) return;
    const int where = hash == 0 ? file : book.fileOf(done.href.substr(0, hash));
    if (where < 0) return;
    Note note;
    note.href = done.href;
    note.label = label;
    note.file = where;
    note.anchor = done.href.substr(hash + 1);
    all.notes.push_back(std::move(note));
  }

  // ---- Notes

  bool isWantedId(const char* id) const {
    return std::any_of(all.notes.begin(), all.notes.end(),
                       [this, id](const Note& note) { return isWanted(note) && note.anchor == id; });
  }

  void start(const char* name, const XML_Char** atts, const char* id) {
    if (!isWantedId(id)) return;
    const bool block = isBlock(name);
    // A place in the middle of a paragraph is no note. The way back from a note leads there.
    if (!block && (blocks.empty() || textInBlock)) return;
    target =
        static_cast<int>(std::find_if(all.notes.begin(), all.notes.end(),
                                      [this, id](const Note& note) { return isWanted(note) && note.anchor == id; }) -
                         all.notes.begin());
    text.clear();
    style = 0;
    fits = !isLarge(name);
    after = false;
    ownNumber = false;
    aside = strcmp(name, "aside") == 0 && isTyped(atts, "note") && file == book.chapter;
    endDepth = block ? depth : blocks.back().depth;
    endsNote = block ? isHolder(name) : blocks.back().holder;
  }

  void goOn(const char* name) {
    if (isLarge(name)) fits = false;
    if (strcmp(name, "br") == 0 || (isBlock(name) && !text.empty())) newLine();
    if (styleOf(name)) setStyle(name, true);
  }

  static uint8_t styleOf(const char* name) {
    if (oneOf(name, {"em", "i", "cite", "dfn", "var"})) return EpdFontFamily::ITALIC;
    if (oneOf(name, {"b", "strong"})) return EpdFontFamily::BOLD;
    if (strcmp(name, "sup") == 0) return EpdFontFamily::SUP;
    return strcmp(name, "sub") == 0 ? EpdFontFamily::SUB : 0;
  }

  void setStyle(const char* name, const bool on) {
    const uint8_t bit = styleOf(name);
    style = static_cast<uint8_t>(on ? style | bit : style & ~bit);
    text += '\x01';
    text += static_cast<char>('@' + style);
  }

  void newLine() {
    while (!text.empty() && text.back() == ' ') text.pop_back();
    if (!text.empty() && text.back() != '\n') text += '\n';
  }

  void append(const std::string_view piece) {
    if (text.size() > LONGEST_NOTE) return;
    for (const char c : piece) {
      if (!isSpace(c)) {
        text += c;
      } else if (!text.empty() && text.back() != ' ' && text.back() != '\n') {
        text += ' ';
      }
    }
  }

  // Without the number that the book sets before the note, because the page sets its own mark there.
  std::string_view withoutNumber(const std::string_view note) const {
    size_t at = 0;
    const auto skip = [&](const char* signs) {
      while (at < note.size() && (note[at] == '\x01' || strchr(signs, note[at]))) at += note[at] == '\x01' ? 2 : 1;
    };
    skip(" [(");
    if (!ownNumber) {
      const std::string& label = all.notes[target].label;
      if (!note.substr(at).starts_with(label)) return note;
      at += label.size();
      const bool closed =
          at < note.size() && strchr(".:)]", note[at]) && (at + 1 == note.size() || note[at + 1] == ' ');
      if (!closed && (at == note.size() || note[at] != '\x01')) return note;
    }
    skip(" .:)]");
    // The style of the first words stays.
    if (at >= 2 && at <= note.size() && note[at - 2] == '\x01') at -= 2;
    return note.substr(std::min(at, note.size()));
  }

  void finish(const bool whole) {
    std::string_view found = text;
    while (!found.empty() && (isSpace(found.back()) || found.ends_with("\x01@"))) {
      found.remove_suffix(isSpace(found.back()) ? 1 : 2);
    }
    found = withoutNumber(found);
    Note& note = all.notes[target];
    target = -1;
    after = false;
    note.mark = "?";  // The marks are counted when all files are read.
    if (!whole || !fits || found.empty() || found.size() > LONGEST_NOTE) return;
    if (!all.letters) all.letters = HalMemory::allocatePsram(Notes::TEXT_ROOM);
    if (!all.letters || all.lettersUsed + found.size() > Notes::TEXT_ROOM) return;
    char* const at = reinterpret_cast<char*>(all.letters.get()) + all.lettersUsed;
    memcpy(at, found.data(), found.size());
    all.lettersUsed += found.size();
    note.text = {at, found.size()};
    note.aside = aside;
  }

  struct Block {
    int depth;
    bool holder;
  };
  struct Link {
    int depth = 0;
    std::string href;
    std::string text;
    bool typed = false, back = false, raised = false, textBefore = false;
    size_t noteLength = 0;
  };

  Notes& all;
  const Notes::Book& book;
  const int file;
  XML_Parser parser = nullptr;
  VisibleTextUtils::Scope scope;
  int depth = 0;
  std::vector<Block> blocks;  // that are open
  bool textInBlock = false;
  bool raised = false;
  Link link;

  int target = -1;  // the note read now, in all.notes. A pointer would not live through a new mark.
  std::string text;
  uint8_t style = 0;
  bool fits = false;
  bool aside = false;
  bool ownNumber = false;
  bool endsNote = false;  // the note ends where its block ends, at endDepth
  bool after = false;     // that block has ended, and nothing shows yet if the note goes on
  int endDepth = 0;
};

void Notes::read(const Book& book) {
  notes.clear();
  lettersUsed = 0;
  {
    NoteScanner scanner(*this, book, book.chapter);
    book.read(book.chapter, scanner);
  }
  std::vector<int> files;
  for (const Note& note : notes) {
    if (note.file != book.chapter && std::find(files.begin(), files.end(), note.file) == files.end()) {
      files.push_back(note.file);
    }
  }
  for (const int file : files) {
    NoteScanner scanner(*this, book, file);
    book.read(file, scanner);
  }

  int count = 0;
  for (Note& note : notes) {
    if (note.mark.empty()) continue;
    ++count;
    note.mark = count == 1 ? "\u2020" : count == 2 ? "\u2021" : std::to_string(count);
  }
}

Note* Notes::find(const char* href) {
  const auto found = std::find_if(notes.begin(), notes.end(), [href](const Note& note) { return note.href == href; });
  return found == notes.end() ? nullptr : &*found;
}

const Note* Notes::asideWith(const char* id) const {
  const auto found =
      std::find_if(notes.begin(), notes.end(), [id](const Note& note) { return note.aside && note.anchor == id; });
  return found == notes.end() ? nullptr : &*found;
}

}  // namespace lamplight

#endif
