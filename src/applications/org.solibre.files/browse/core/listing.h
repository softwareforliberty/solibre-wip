// What a folder's list shows (desktop R54, Files window; files-app R21 to R25,
// R30): every entry read with its kind, icon and texts, the rows a window
// shows of them in its sort, hidden setting and filter, the cap, and the names
// and dates as Files shows them. Pure.
#ifndef SOLIBRE_FILES_CORE_LISTING_H_
#define SOLIBRE_FILES_CORE_LISTING_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "files_ports.h"

namespace solibre::files {

/// The `…` that cuts a name or leaves out crumbs, and the `—` of a size, a
/// date or a count that can't be read.
inline constexpr std::string_view kEllipsis = "\xE2\x80\xA6";
inline constexpr std::string_view kDash = "\xE2\x80\x94";

/// The folder of the home folder that is hidden whatever its name.
inline constexpr std::string_view kHiddenHomeFolder = "library";

/// A folder's entry count as the folder list and Properties show it: `1 item`,
/// `<n> items`, `10,000+ items` over the cap, or `—` when it can't be read
/// (R27).
[[nodiscard]] std::string CountText(
    const std::expected<std::size_t, int> &count);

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
  std::string kind_text;
  std::string size_text;
  /// The entry's modified time as text, or `—` when it can't be read.
  std::string modified_text;
  /// The name of the row's icon: `folder`, `document` or one of the kinds'.
  std::string icon;
  Kind kind = Kind::kOther;
  std::uint64_t size = 0;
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
  Listing(std::vector<Entry> entries, bool home_folder);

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
  Column column = Column::kName;
  bool descending = false;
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

/// A size as Files writes it: `<n> bytes` (`1 byte`), or one decimal, rounded
/// half up, of the first of KB, MB, GB and TB (powers of 1,000) that keeps it
/// below `1000.0`, or of TB.
[[nodiscard]] std::string SizeText(std::uint64_t bytes);

/// A time of day, seconds since the epoch, as `YYYY-MM-DD HH:MM` in UTC.
[[nodiscard]] std::string DateText(std::int64_t seconds);

/// As `DateText`, with the seconds and the zone: `2026-12-14 09:30:05 UTC`.
[[nodiscard]] std::string LongDateText(std::int64_t seconds);

/// `name` as valid UTF-8: each byte that isn't part of a valid sequence is
/// U+FFFD.
[[nodiscard]] std::string Printable(std::string_view name);

/// `name` as a title or a toolbar shows it: `Printable`, then, when that is
/// over 128 bytes, cut at the last character boundary within 125 bytes and
/// ended with `…`.
[[nodiscard]] std::string DisplayName(std::string_view name);

/// `text` with its ASCII letters lowered, which is how the search and the
/// filter compare.
std::string Lowered(std::string_view text);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_LISTING_H_
