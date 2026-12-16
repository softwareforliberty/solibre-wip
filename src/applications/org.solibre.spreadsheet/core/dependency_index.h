// Which formulas read a cell (spreadsheet R10, design Approach): a list per
// cell for a reference and, for a range, a segment tree over the rows of each
// column it covers, so a range costs its columns and a few nodes each and
// never its cells. A column's tree is built when a formula first reads it.
// Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_DEPENDENCY_INDEX_H_
#define SOLIBRE_SPREADSHEET_CORE_DEPENDENCY_INDEX_H_

#include <array>
#include <cstdint>
#include <span>

#include <solibre/toolkit/memory.h>

#include "address.h"
#include "formula.h"

namespace solibre::spreadsheet {

class DependencyIndex {
 public:
  /// The nodes on a cell's way from its leaf to the root of its column's
  /// tree: its readers are the lists of those nodes, level 0 to `kLevels - 1`.
  static constexpr int kLevels = 11;

  /// An index with no entries, which takes no memory.
  explicit DependencyIndex(toolkit::MemoryPort &memory) : memory_(&memory) {}

  /// Records that the formula cell `dependent` reads each of `reads`, as many
  /// times as it appears there; all or none, false when the memory isn't
  /// there.
  [[nodiscard]] bool Add(std::span<const CellBox> reads,
                         std::uint32_t dependent);
  /// Forgets what `Add` recorded for the same arguments. Never allocates, and
  /// leaves the lists their room, so adding the same entries again can't fail.
  void Remove(std::span<const CellBox> reads, std::uint32_t dependent);

  /// The formulas reading the cell through its node at `level`.
  [[nodiscard]] std::span<const std::uint32_t> Readers(int row, int column,
                                                       int level) const;

 private:
  using Tree = toolkit::FallibleArray<toolkit::FallibleVector<std::uint32_t>>;

  [[nodiscard]] bool EnsureColumn(int column);

  toolkit::MemoryPort *memory_;
  std::array<Tree, kColumns> columns_;
};

}  // namespace solibre::spreadsheet

#endif  // SOLIBRE_SPREADSHEET_CORE_DEPENDENCY_INDEX_H_
