// The rows of a list the worker wants from its app (toolkit-demo R42): the
// rows shown, the range around them, and when the range is worth sending.
// Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_ROWS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_ROWS_H_

#include <cstdint>
#include <optional>
#include <set>

#include "scene_tree.h"

namespace solibre::display {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// The rows from `first` to `last`, both included.
struct RowRange {
  std::uint32_t first = 0;
  std::uint32_t last = 0;
  friend bool operator==(const RowRange &, const RowRange &) = default;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The rows of `list` that a box `height` units high shows when the list is
/// scrolled by `offset` units, a row that is shown in part included; nothing
/// for a list of no rows or no height.
[[nodiscard]] std::optional<RowRange> ShownRows(const ListProps &list,
                                                double offset, double height);

/// The rows the worker wants held: from one `height` above the shown rows to
/// one `height` below them, within the list's rows.
[[nodiscard]] std::optional<RowRange> WantedRows(const ListProps &list,
                                                 double offset, double height);

/// The row indexes of the children of the list `list` in `tree`.
[[nodiscard]] std::set<std::uint32_t> HeldRows(const Tree &tree, NodeId list);

/// What one list remembers of the ranges it asked for: it gives a range only
/// when the range holds a row the list does not and it is not what was last
/// sent, or a commit changed the list's `rows` or removed a row since.
class RowsTracker {
 public:
  /// The list was committed: it has `rows` rows and holds `held`.
  void OnCommit(std::uint32_t rows, const std::set<std::uint32_t> &held);

  /// The range to send for the wanted range `wanted` when the list holds
  /// `held`, or nothing. A range given is the last sent from now on.
  [[nodiscard]] std::optional<RowRange> Due(
      const std::optional<RowRange> &wanted,
      const std::set<std::uint32_t> &held);

 private:
  std::uint32_t rows_ = 0;
  std::set<std::uint32_t> held_;
  std::optional<RowRange> sent_;
  bool changed_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_ROWS_H_
