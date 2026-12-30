#include "pages/grid_edits.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/grid.h>
#include <solibre/toolkit/types.h>

namespace solibre::demo {
namespace {

using toolkit::Ignore;

// A cell's text is at most 256 bytes, as the grid holds it.
constexpr std::size_t kMostBytes = 256;
constexpr unsigned char kContinuationMask = 0xC0;
constexpr unsigned char kContinuation = 0x80;

// `text` cut at 256 bytes on a character boundary.
std::string CutAtMost(std::string text) {
  if (text.size() <= kMostBytes) {
    return text;
  }
  std::size_t kept = kMostBytes;
  while (kept > 0 && (static_cast<unsigned char>(text[kept]) &
                      kContinuationMask) == kContinuation) {
    --kept;
  }
  text.resize(kept);
  return text;
}

// Sets the cell to `text`, as a number when it is in Number syntax and as
// text otherwise, and keeps it in `cells`. An empty text clears it.
void SetShown(toolkit::Grid &grid, DemoGridCells &cells, toolkit::Cell cell,
              const std::string &text) {
  auto set =
      grid.SetCell(cell.row, cell.column, text, toolkit::CellKind::kNumber);
  if (!set && set.error() == toolkit::Error::kTextInvalid) {
    set = grid.SetCell(cell.row, cell.column, text, toolkit::CellKind::kStart);
  }
  if (set) {
    cells.Set(cell.row, cell.column, text);
  }
}

}  // namespace

std::string CommittedText(std::string_view shown,
                          const toolkit::GridCommit &commit) {
  return commit.after_input ? std::string(shown) + commit.text : commit.text;
}

std::string DemoGridCells::Shown(std::uint32_t row,
                                 std::uint32_t column) const {
  const auto found = shown_.find({row, column});
  return found == shown_.end() ? std::string() : found->second;
}

void DemoGridCells::Set(std::uint32_t row, std::uint32_t column,
                        std::string_view text) {
  if (text.empty()) {
    shown_.erase({row, column});
  } else {
    shown_.insert_or_assign({row, column}, std::string(text));
  }
}

void WatchGridEdits(toolkit::Grid &grid,
                    const std::shared_ptr<DemoGridCells> &cells) {
  // The handlers are the grid's, so the grid outlives each call.
  toolkit::Grid *const watched = &grid;
  grid.OnStartEdit([watched, cells](toolkit::Cell cell, toolkit::EditPlace) {
    Ignore(watched->OpenEdit(cell.row, cell.column, toolkit::EditPlace::kCell,
                             cells->Shown(cell.row, cell.column)));
  });
  // The grid adds the pending text to what the edit opens with.
  grid.OnPending([watched](toolkit::Cell cell, const std::string &) {
    Ignore(watched->OpenEdit(cell.row, cell.column, toolkit::EditPlace::kCell,
                             ""));
  });
  grid.OnCommit(
      [watched, cells](toolkit::Cell cell, const toolkit::GridCommit &commit) {
        std::string text =
            CommittedText(cells->Shown(cell.row, cell.column), commit);
        SetShown(*watched, *cells, cell, CutAtMost(std::move(text)));
      });
  grid.OnClear([watched, cells](toolkit::Cell cell) {
    SetShown(*watched, *cells, cell, "");
  });
}

}  // namespace solibre::demo
