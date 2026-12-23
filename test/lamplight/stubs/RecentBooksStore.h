#pragma once

#include <string>
#include <vector>

struct RecentBook {
  std::string path;
};

class RecentBooksStore {
 public:
  static RecentBooksStore& getInstance() {
    static RecentBooksStore store;
    return store;
  }
  const std::vector<RecentBook>& getBooks() const { return books; }
  bool removeByPath(const std::string& path) {
    return std::erase_if(books, [&](const RecentBook& book) { return book.path == path; }) > 0;
  }
  std::vector<RecentBook> books;
};

#define RECENT_BOOKS RecentBooksStore::getInstance()
