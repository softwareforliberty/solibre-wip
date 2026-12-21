#include "listing.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/ports.h>

namespace solibre::files {

namespace {

constexpr std::string_view kMore = "More items not shown";

// The name of the icon of an entry's kind: `folder`, or one of the kinds', or
// `document` for the rest.
std::string IconOf(fileoperations::EntryKind kind) {
  // In the order of `EntryKind`.
  static constexpr std::array<std::string_view, 10> kIcons{
      "folder", "document", "document", "document", "text",
      "image",  "pdf",      "audio",    "video",    "archive"};
  return std::string(kIcons.at(static_cast<std::size_t>(kind)));
}

// A hidden entry: a name that starts with a dot, and in the home folder
// `library`.
bool IsHidden(const std::string &name, bool home_folder) {
  return name.front() == '.' ||
         (home_folder && name == fileoperations::kHiddenHomeFolder);
}

Row RowOf(fileoperations::Entry entry, bool home_folder) {
  Row row;
  const fileoperations::EntryKind kind = fileoperations::EntryKindOf(entry);
  row.shown = fileoperations::Printable(entry.name);
  row.key = fileoperations::Lowered(entry.name);
  row.kind_text = fileoperations::KindText(kind);
  row.icon = IconOf(kind);
  row.size_text = entry.kind == fileoperations::Kind::kDocument
                      ? fileoperations::SizeText(entry.size)
                      : std::string(fileoperations::kDash);
  row.modified_text = entry.modified ? fileoperations::DateText(*entry.modified)
                                     : std::string(fileoperations::kDash);
  row.kind = entry.kind;
  row.size = entry.size;
  row.modified = entry.modified;
  row.hidden = IsHidden(entry.name, home_folder);
  row.name = std::move(entry.name);
  return row;
}

// Whether `a` comes before `b` by name: the lowered names, then the names.
bool NameBefore(const Row &a, const Row &b) {
  return a.key != b.key ? a.key < b.key : a.name < b.name;
}

// Whether `a` comes before `b` by size when documents are by their bytes, and
// the answer is not a tie: a document before the others, then by bytes.
// `folders` is whether both are folders, whose order is by name under Size.
std::optional<bool> BySize(const Row &a, const Row &b, bool folders) {
  const bool a_document = a.kind == fileoperations::Kind::kDocument;
  const bool b_document = b.kind == fileoperations::Kind::kDocument;
  if (!folders && a_document != b_document) {
    return a_document;
  }
  if (a_document && b_document && a.size != b.size) {
    return a.size < b.size;
  }
  return std::nullopt;
}

// Whether `a` comes before `b` in `column`'s order, ties by name.
bool Before(const Row &a, const Row &b, Column column, bool folders) {
  std::optional<bool> decided;
  if (column == Column::kKind && a.kind_text != b.kind_text) {
    decided = a.kind_text < b.kind_text;
  } else if (column == Column::kSize) {
    decided = BySize(a, b, folders);
  } else if (column == Column::kModified && a.modified != b.modified) {
    decided = a.modified < b.modified;
  }
  return decided.value_or(NameBefore(a, b));
}

}  // namespace

Listing::Listing(std::vector<fileoperations::Entry> entries, bool home_folder)
    : more_(entries.size() > fileoperations::kMostEntries) {
  if (more_) {
    entries.resize(fileoperations::kMostEntries);
  }
  rows_.reserve(entries.size());
  for (fileoperations::Entry &entry : entries) {
    if (!entry.name.empty()) {
      rows_.push_back(RowOf(std::move(entry), home_folder));
    }
  }
}

Arrangement::Arrangement(std::shared_ptr<const Listing> listing,
                         std::vector<std::size_t> order)
    : listing_(std::move(listing)), order_(std::move(order)) {
  more_row_.name = std::string(kMore);
  more_row_.shown = more_row_.name;
  more_row_.more = true;
}

const Row &Arrangement::RowAt(std::size_t at) const {
  return at < order_.size() ? listing_->Rows()[order_[at]] : more_row_;
}

Arrangement Arrange(std::shared_ptr<const Listing> listing,
                    const ViewOptions &options) {
  const std::string filter = fileoperations::Lowered(options.filter);
  const std::vector<Row> &rows = listing->Rows();
  // The folders and the rest, each in its own order, which a reversed sort
  // reverses apart.
  std::array<std::vector<std::size_t>, 2> parts;
  for (std::size_t at = 0; at < rows.size(); ++at) {
    const Row &row = rows[at];
    const bool left_out =
        (row.hidden && !options.hidden) ||
        (!filter.empty() &&
         !fileoperations::Lowered(row.shown).contains(filter));
    if (!left_out) {
      parts.at(row.kind == fileoperations::Kind::kFolder ? 0 : 1).push_back(at);
    }
  }
  std::vector<std::size_t> order;
  order.reserve(parts[0].size() + parts[1].size());
  for (std::size_t part = 0; part < parts.size(); ++part) {
    std::vector<std::size_t> &indexes = parts.at(part);
    const bool folders = part == 0;
    std::ranges::sort(indexes, [&](std::size_t a, std::size_t b) {
      return Before(rows[a], rows[b], options.column, folders);
    });
    if (options.descending) {
      std::ranges::reverse(indexes);
    }
    order.insert(order.end(), indexes.begin(), indexes.end());
  }
  return {std::move(listing), std::move(order)};
}
}  // namespace solibre::files
