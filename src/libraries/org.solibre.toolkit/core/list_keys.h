// What a list's keys select (toolkit-parts R7, R8): Home, End, the pages and
// type-ahead. Pure: the clock and the list's rows come in as arguments.
#ifndef SOLIBRE_TOOLKIT_CORE_LIST_KEYS_H_
#define SOLIBRE_TOOLKIT_CORE_LIST_KEYS_H_

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include <solibre/toolkit/types.h>

#include "ports.h"

namespace solibre::toolkit::detail {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// What a press did to a list.
struct ListKeyResult {
  /// Whether the list took the press, which then reaches no key handler.
  bool taken = false;
  /// The row the press selects, if it does.
  std::optional<std::uint32_t> select;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

class ListKeys {
 public:
  /// The text of the row of the number given.
  using TextOfRow = std::function<std::string(std::uint32_t row)>;

  /// Turns type-ahead on, searching the rows by their text; an empty
  /// function turns it off.
  void SetTypeAhead(TextOfRow text_of_row);

  /// What `key`, pressed at `now`, does to a list of `rows` rows with
  /// `selected` selected and `rows_shown` rows wholly shown. Only a press with
  /// no Super, Alt or Ctrl held is taken, and only a key of the list's:
  /// Home, End, Page Up, Page Down, and, with type-ahead on, one that makes
  /// text that is no control character's.
  [[nodiscard]] ListKeyResult Press(const Key &key, TimePoint now,
                                    std::uint32_t rows,
                                    std::optional<std::uint32_t> selected,
                                    std::uint32_t rows_shown);

 private:
  // Adds `text` to the search, which starts again when a second has passed
  // since the last press that added to it, and gives the first row of `rows`
  // that starts with it.
  [[nodiscard]] std::optional<std::uint32_t> Search(const std::string &text,
                                                    TimePoint now,
                                                    std::uint32_t rows);

  TextOfRow text_of_row_;
  std::string search_;
  std::optional<TimePoint> last_press_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_LIST_KEYS_H_
