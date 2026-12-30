// What the Collections page's grid does with its edits (grid-cell-editor R12):
// the demo handles the grid's events itself, as the grid has no default
// commit.
#ifndef SOLIBRE_DEMO_PAGES_GRID_EDITS_H_
#define SOLIBRE_DEMO_PAGES_GRID_EDITS_H_

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/grid.h>

namespace solibre::demo {

/// The shown text of each cell of the demo's grid; a cell with none is empty.
class DemoGridCells {
 public:
  /// The cell's shown text.
  [[nodiscard]] std::string Shown(std::uint32_t row,
                                  std::uint32_t column) const;
  /// Keeps `text` as the cell's shown text; an empty one forgets the cell.
  void Set(std::uint32_t row, std::uint32_t column, std::string_view text);

 private:
  std::map<std::pair<std::uint32_t, std::uint32_t>, std::string> shown_;
};

/// The text a commit sets the cell to: the commit's text, after the cell's
/// `shown` text when the commit follows input made before the edit opened.
[[nodiscard]] std::string CommittedText(std::string_view shown,
                                        const toolkit::GridCommit &commit);

/// Sets `grid`'s handlers for starting, typing, committing and clearing an
/// edit, which read and keep `cells`. The handlers live as long as the grid,
/// and so does `cells`, which they share.
void WatchGridEdits(toolkit::Grid &grid,
                    const std::shared_ptr<DemoGridCells> &cells);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_GRID_EDITS_H_
