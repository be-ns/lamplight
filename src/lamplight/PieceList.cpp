#include "PieceList.h"

#if LAMPLIGHT

#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <limits>

using lamplight::Catalog;
using lamplight::Day;
using lamplight::FolderList;
using lamplight::IssueFile;
using lamplight::PieceRef;
using lamplight::PieceState;
using lamplight::SourceKind;

void PieceList::load(LampShelf& shelf, const PieceFilter& filter, const Order order) {
  entries.clear();
  keys.clear();
  files.reset();
  source = filter.source;
  if (source >= shelf.sources().size()) return;
  Catalog catalog;
  if (catalog.open(shelf.sources()[source])) {
    loadCatalog(shelf, catalog, filter);
  } else {
    loadFolder(shelf, order);
  }
}

void PieceList::loadCatalog(LampShelf& shelf, const Catalog& catalog, const PieceFilter& filter) {
  struct Dated {
    Day day;
    bool dropped;
    Entry entry;
  };
  const lamplight::Source& from = shelf.sources()[source];
  // An issue keeps its order, also when something in it was dropped.
  const bool oneIssue = !filter.issue.empty();
  std::vector<Dated> found;
  for (size_t i = 0; i < catalog.size(); ++i) {
    const lamplight::IssueRef ref = catalog.at(i);
    if (oneIssue && filter.issue != ref.key) continue;
    if (!filter.kind.empty() && filter.kind != ref.kind) continue;
    IssueFile issue;
    if (!issue.open(from, ref.key)) continue;
    const auto key = static_cast<uint16_t>(keys.size());
    keys.emplace_back(ref.key);
    for (size_t k = 0; k < issue.size(); ++k) {
      const PieceRef piece = issue.at(k);
      if (!filter.topic.empty() && filter.topic != piece.topic) continue;
      const bool dropped = !oneIssue && shelf.stateOf(issue.pathOf(k), false, 0) == PieceState::Dropped;
      found.push_back({piece.published > 0 ? piece.published : piece.added, dropped, {key, static_cast<uint16_t>(k)}});
    }
  }
  if (!oneIssue) {
    // Pieces of one day: a lesson sent later is newer, and an article keeps its place.
    const bool laterFirst = from.kind == SourceKind::Lessons;
    if (laterFirst) std::reverse(found.begin(), found.end());
    std::stable_sort(found.begin(), found.end(),
                     [](const Dated& a, const Dated& b) { return a.dropped != b.dropped ? b.dropped : a.day > b.day; });
  }
  entries.reserve(found.size());
  for (const Dated& one : found) entries.push_back(one.entry);
}

void PieceList::loadFolder(LampShelf& shelf, const Order order) {
  files = makeUniqueNoThrow<FolderList>(shelf.sources()[source]);
  if (!files) {
    LOG_ERR("LAMP", "OOM: folder list");
    return;
  }
  const auto count = static_cast<uint16_t>(std::min<size_t>(files->size(), std::numeric_limits<uint16_t>::max()));
  if (order == Order::Newest) {
    for (uint16_t i = 0; i < count; ++i) entries.push_back({0, i});
    return;
  }
  std::vector<uint8_t> group(count);
  for (uint16_t i = 0; i < count; ++i) {
    const Day added = files->added(i);
    switch (shelf.stateOf(files->pathOf(i), shelf.sources()[source].filesAreNew() && added > 0, added)) {
      case PieceState::Reading:
        group[i] = 0;
        break;
      case PieceState::New:
        group[i] = 1;
        break;
      case PieceState::Shelf:
        group[i] = 2;
        break;
      case PieceState::Finished:
        group[i] = 3;
        break;
      case PieceState::Dropped:
        group[i] = 4;
        break;
    }
    entries.push_back({0, i});
  }
  std::stable_sort(entries.begin(), entries.end(),
                   [&](const Entry& a, const Entry& b) { return group[a.piece] < group[b.piece]; });
}

std::vector<LampPiece> PieceList::page(LampShelf& shelf, const size_t first, const size_t count) const {
  std::vector<LampPiece> pieces;
  IssueFile issue;
  for (size_t i = first; i < std::min(entries.size(), first + count); ++i) {
    LampPiece piece;
    if (files) {
      if (!shelf.describe(files->pathOf(entries[i].piece), piece)) continue;
    } else {
      const std::string& key = keys[entries[i].issue];
      if (issue.key() != key && !issue.open(shelf.sources()[source], key.c_str())) continue;
      shelf.describe(issue, entries[i].piece, source, piece);
    }
    pieces.push_back(std::move(piece));
  }
  return pieces;
}

std::vector<std::string> PieceList::topics(const lamplight::Source& source) {
  std::vector<std::string> found;
  Catalog catalog;
  if (!catalog.open(source)) return found;
  for (size_t i = 0; i < catalog.size(); ++i) {
    IssueFile issue;
    if (!issue.open(source, catalog.at(i).key)) continue;
    for (size_t k = 0; k < issue.size(); ++k) {
      const std::string topic = issue.at(k).topic;
      const auto at = std::lower_bound(found.begin(), found.end(), topic);
      if (!topic.empty() && (at == found.end() || *at != topic)) found.insert(at, topic);
    }
  }
  return found;
}

#endif
