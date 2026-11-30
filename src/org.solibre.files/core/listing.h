// What a folder's list shows (desktop R54, Files window): the entries left out,
// their order, their kinds and sizes as text, the cap, and the names as Files
// shows them. Pure.
#ifndef SOLIBRE_FILES_CORE_LISTING_H_
#define SOLIBRE_FILES_CORE_LISTING_H_

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "files_ports.h"

namespace solibre::files {

/// A row of the list.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the view reads.
struct Row {
  /// The entry's own name, which a path is made of.
  std::string name;
  /// The name as the row shows it: valid UTF-8, each bad byte U+FFFD.
  std::string shown;
  std::string kind_text;
  std::string size_text;
  Kind kind = Kind::kOther;
  /// The last row of a folder of more than `kMostEntries` entries.
  bool more = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The rows of one folder's entries. A value: a view keeps the one its list
/// was built for.
class Listing {
 public:
  Listing() = default;

  /// The rows of `entries`, as a source gives them: the first
  /// `kMostEntries` are taken, dot names counted, then the dot names are left
  /// out and the rest put in order, folders first, each by name (code points
  /// after lowering ASCII letters). A row `More items not shown` ends the
  /// list when there were more.
  explicit Listing(std::vector<Entry> entries);

  [[nodiscard]] const std::vector<Row> &Rows() const { return rows_; }

 private:
  std::vector<Row> rows_;
};

/// A size as Files writes it: `<n> bytes` (`1 byte`), or one decimal, rounded
/// half up, of the first of KB, MB, GB and TB (powers of 1,000) that keeps it
/// below `1000.0`, or of TB.
[[nodiscard]] std::string SizeText(std::uint64_t bytes);

/// `name` as valid UTF-8: each byte that isn't part of a valid sequence is
/// U+FFFD.
[[nodiscard]] std::string Printable(std::string_view name);

/// `name` as a title or a toolbar shows it: `Printable`, then, when that is
/// over 128 bytes, cut at the last character boundary within 125 bytes and
/// ended with `…`.
[[nodiscard]] std::string DisplayName(std::string_view name);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_LISTING_H_
