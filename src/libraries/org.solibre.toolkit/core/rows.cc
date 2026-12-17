#include "rows.h"

#include <algorithm>
#include <cstdint>
#include <set>

#include "scene/limits.h"

namespace solibre::toolkit::detail {

RowsChange RowsToChange(const std::set<std::uint32_t> &held,
                        std::uint32_t first, std::uint32_t last) {
  RowsChange change;
  last = std::min(last, display::scene::kMaxRows - 1);
  if (first > last) {
    return change;
  }
  change.wanted = last - first + 1;
  for (std::uint32_t row = first; row <= last; ++row) {
    if (!held.contains(row)) {
      change.build.push_back(row);
    }
  }
  for (const std::uint32_t row : held) {
    if (row < first || row > last) {
      change.drop.push_back(row);
    }
  }
  return change;
}

}  // namespace solibre::toolkit::detail
