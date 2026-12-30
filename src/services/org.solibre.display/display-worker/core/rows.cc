#include "rows.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <set>

#include "scene/limits.h"
#include "scene_tree.h"

namespace solibre::display {
namespace {

// The row that holds the position `y` in a list of rows `row_height` high,
// which may be before the first row.
double RowAt(double y, int row_height) { return std::floor(y / row_height); }

// The range of rows that meet `from` to `to` units of a list's content, kept
// within its rows.
std::optional<RowRange> RowsBetween(const ListProps &list, double from,
                                    double to) {
  const std::uint32_t most = std::min(list.rows, scene::kMaxRows);
  if (most == 0 || to <= from) {
    return std::nullopt;
  }
  const double first = std::max(0.0, RowAt(from, list.row_height));
  const double last = std::ceil(to / list.row_height) - 1;
  if (last < first || first >= most) {
    return std::nullopt;
  }
  return RowRange{
      .first = static_cast<std::uint32_t>(first),
      .last = static_cast<std::uint32_t>(std::min(last, most - 1.0))};
}

}  // namespace

std::optional<RowRange> ShownRows(const ListProps &list, double offset,
                                  double height) {
  return RowsBetween(list, offset, offset + height);
}

std::optional<RowRange> WantedRows(const ListProps &list, double offset,
                                   double height) {
  const std::optional<RowRange> shown = ShownRows(list, offset, height);
  if (!shown) {
    return std::nullopt;
  }
  const double top = static_cast<double>(shown->first) * list.row_height;
  const double bottom =
      (static_cast<double>(shown->last) + 1) * list.row_height;
  return RowsBetween(list, top - height, bottom + height);
}

std::set<std::uint32_t> HeldRows(const Tree &tree, NodeId list) {
  std::set<std::uint32_t> held;
  if (const Node *node = tree.Find(list)) {
    for (const NodeId child : node->children) {
      held.insert(tree.Find(child)->row);
    }
  }
  return held;
}

void RowsTracker::OnCommit(std::uint32_t rows,
                           const std::set<std::uint32_t> &held) {
  const bool lost = !std::ranges::includes(held, held_);
  changed_ = changed_ || rows != rows_ || lost;
  rows_ = rows;
  held_ = held;
}

std::optional<RowRange> RowsTracker::Due(const std::optional<RowRange> &wanted,
                                         const std::set<std::uint32_t> &held) {
  if (!wanted) {
    return std::nullopt;
  }
  bool missing = false;
  for (std::uint32_t row = wanted->first; row <= wanted->last && !missing;
       ++row) {
    missing = !held.contains(row);
  }
  if (!missing || (sent_ == wanted && !changed_)) {
    return std::nullopt;
  }
  sent_ = wanted;
  changed_ = false;
  return wanted;
}

}  // namespace solibre::display
