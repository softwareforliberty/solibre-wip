// The bytes a caret and an anchor select, which an area and a field both read.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SELECTION_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SELECTION_H_

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>

namespace solibre::display {

/// The bytes between `caret` and `anchor`, `[first, last)`, or nothing when
/// they are one place.
inline std::optional<std::pair<std::size_t, std::size_t>> SelectionBetween(
    std::size_t caret, std::size_t anchor) {
  if (caret == anchor) {
    return std::nullopt;
  }
  return std::pair{std::min(caret, anchor), std::max(caret, anchor)};
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SELECTION_H_
