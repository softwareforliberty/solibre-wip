// What a folder's list shows (desktop R54, Files window; files-app R21 to R25,
// R30; file-libraries R3): every entry read with its kind and texts, the rows
// a window shows of them in its sort, hidden setting and filter, the cap, and
// the names and dates as Files shows them. Pure.
#ifndef SOLIBRE_FILE_CHOOSER_LISTING_H_
#define SOLIBRE_FILE_CHOOSER_LISTING_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/ports.h>

namespace solibre::filechooser {

/// A row of the list.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the view reads.
struct Row {
  /// The entry's own name, which a path is made of.
  std::string name;
  /// The name as the row shows it: valid UTF-8, each bad byte U+FFFD.
  std::string shown;
  /// The name lowered, ASCII letters only: what names are ordered by.
  std::string key;
  /// The entry's kind as text (`Folder`, `PDF`).
  std::string kind_text;
  /// The entry's size as text, or `—`.
  std::string size_text;
  /// The entry's modified time as text, or `—` when it can't be read.
  std::string modified_text;
  /// The row's entry kind, which gives its icon (R12).
  fileoperations::EntryKind icon = fileoperations::EntryKind::kDocument;
  /// What the entry is, as the file system tells it.
  fileoperations::Kind kind = fileoperations::Kind::kOther;
  /// The entry's size in bytes.
  std::uint64_t size = 0;
  /// The entry's modified time, seconds since the epoch, when it can be read.
  std::optional<std::int64_t> modified = std::nullopt;
  /// Whether the entry is a hidden one: a name starting with a dot, or the
  /// home folder's `library`.
  bool hidden = false;
  /// The last row of a folder of more than `kMostEntries` entries.
  bool more = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Every entry of one folder, as rows. A value: a view keeps the one its list
/// was built for.
class Listing {
 public:
  Listing() = default;

  /// The rows of `entries`, as a source gives them: the first `kMostEntries`
  /// are taken, dot names counted, and each is kept, hidden or not, in the
  /// order read, with its kind, icon and texts. An entry with no name is
  /// dropped. `home_folder` is whether the folder is the home folder, whose
  /// `library` is hidden.
  Listing(std::vector<fileoperations::Entry> entries, bool home_folder);

  /// Every entry kept, in the order read.
  [[nodiscard]] const std::vector<Row> &Rows() const { return rows_; }
  /// Whether the folder held more than `kMostEntries` entries.
  [[nodiscard]] bool More() const { return more_; }

 private:
  std::vector<Row> rows_;
  bool more_ = false;
};

/// What a header button sorts by (R21).
enum class Column : std::uint8_t { kName, kKind, kSize, kModified };

/// A window's way of showing a folder: sort, hidden entries and filter. A new
/// window sorts by name ascending, shows no hidden entry and has no filter.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the window sets.
struct ViewOptions {
  /// The column the rows are sorted by.
  Column column = Column::kName;
  /// Whether the sort is reversed.
  bool descending = false;
  /// Whether hidden entries are shown.
  bool hidden = false;
  /// Shown names must contain it, ASCII letters compared without case.
  std::string filter;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The rows a window shows of a listing: indexes into it, in order, and the
/// row of more items when the listing was cut. Immutable: a view keeps the one
/// its list was built for.
class Arrangement {
 public:
  Arrangement() = default;
  /// The rows of `listing` at the indexes `order`, in that order.
  Arrangement(std::shared_ptr<const Listing> listing,
              std::vector<std::size_t> order);

  /// The rows, the row of more items included.
  [[nodiscard]] std::size_t Size() const {
    return order_.size() + (More() ? 1 : 0);
  }
  /// The rows of entries, which the row of more items isn't one of.
  [[nodiscard]] std::size_t Count() const { return order_.size(); }
  /// Whether the last row is the row of more items.
  [[nodiscard]] bool More() const { return listing_ && listing_->More(); }
  /// The row at `at`, which must be below `Size()`.
  [[nodiscard]] const Row &RowAt(std::size_t at) const;

 private:
  std::shared_ptr<const Listing> listing_;
  std::vector<std::size_t> order_;
  Row more_row_;
};

/// The rows of `listing` as `options` show them: hidden entries left out
/// unless `options.hidden`, those whose shown name doesn't contain the filter
/// left out, folders first in every sort, the rest after, each part by the
/// column (Name by the name lowered; Kind by the kind text; Size by bytes,
/// the folders and the rest but documents by name, those after the documents;
/// Modified by time, an unread one first), ties by name, and both parts
/// reversed when descending. A cut listing ends with the row of more items.
[[nodiscard]] Arrangement Arrange(std::shared_ptr<const Listing> listing,
                                  const ViewOptions &options);

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_LISTING_H_
