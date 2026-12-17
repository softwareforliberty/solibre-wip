// Which rows of a list to build and which to drop (toolkit-demo R42). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_ROWS_H_
#define SOLIBRE_TOOLKIT_CORE_ROWS_H_

#include <cstdint>
#include <set>
#include <vector>

namespace solibre::toolkit::detail {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// The rows an app builds and drops for a range the worker wants, each in
/// ascending order.
struct RowsChange {
  /// The wanted rows the list does not hold.
  std::vector<std::uint32_t> build;
  /// The held rows outside what is wanted.
  std::vector<std::uint32_t> drop;
  /// The range the worker wants, as it was clamped to the most rows a list
  /// has, and the number of rows it holds: 0 when it wants nothing.
  std::uint32_t wanted = 0;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What a list holding the rows `held` changes for the worker's range `first`
/// to `last`, both included. A range with `first` after `last` wants nothing
/// and changes nothing, and no row past the most rows a list has is wanted.
[[nodiscard]] RowsChange RowsToChange(const std::set<std::uint32_t> &held,
                                      std::uint32_t first, std::uint32_t last);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_ROWS_H_
