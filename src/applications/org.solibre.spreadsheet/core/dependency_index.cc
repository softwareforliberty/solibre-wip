#include "dependency_index.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include <solibre/memory/memory.h>

#include "address.h"
#include "formula.h"

// Indices are in range by construction, and the tests run the bounds.
// NOLINTBEGIN(cppcoreguidelines-pro-bounds-constant-array-index)
namespace solibre::spreadsheet {

namespace {

// The rows of a column are the leaves of a tree of 1,024, the next power of
// two over 1,000; node n has children 2n and 2n + 1, the root is 1.
constexpr int kLeaves = 1024;
constexpr std::size_t kLeafBase = kLeaves;
constexpr std::size_t kTreeSize = 2 * kLeafBase;
// A range of 1,000 rows splits into at most 2 nodes a level, below the root.
constexpr int kMostNodesPerColumn = 2 * (DependencyIndex::kLevels - 1);
constexpr int kMostNodesPerBox = kColumns * kMostNodesPerColumn;

// A node of a column's tree.
struct NodeRef {
  int column;
  std::size_t node;
};

// Gives the nodes that together cover the box's rows in each of its columns;
// how many there are.
int Decompose(const CellBox &box, std::array<NodeRef, kMostNodesPerBox> &out) {
  int count = 0;
  for (int column = box.column_first; column <= box.column_last; ++column) {
    auto low = static_cast<std::size_t>(box.row_first) + kLeafBase;
    auto high = static_cast<std::size_t>(box.row_last) + 1 + kLeafBase;
    while (low < high) {
      if ((low & 1U) != 0) {
        out[static_cast<std::size_t>(count++)] = {.column = column,
                                                  .node = low++};
      }
      if ((high & 1U) != 0) {
        out[static_cast<std::size_t>(count++)] = {.column = column,
                                                  .node = --high};
      }
      low >>= 1U;
      high >>= 1U;
    }
  }
  return count;
}

}  // namespace

bool DependencyIndex::EnsureColumn(int column) {
  Tree &tree = columns_[static_cast<std::size_t>(column)];
  if (tree.size() != 0) {
    return true;
  }
  memory::MemoryPort &memory = *memory_;
  return tree.Build(memory, kTreeSize, [&memory](std::size_t) {
    return memory::FallibleVector<std::uint32_t>(memory);
  });
}

bool DependencyIndex::Add(std::span<const CellBox> reads,
                          std::uint32_t dependent) {
  std::array<NodeRef, kMostNodesPerBox> refs{};
  for (std::size_t i = 0; i < reads.size(); ++i) {
    const int count = Decompose(reads[i], refs);
    bool held = true;
    int added = 0;
    for (; added < count && held; ++added) {
      const NodeRef ref = refs[static_cast<std::size_t>(added)];
      held = EnsureColumn(ref.column) &&
             columns_[static_cast<std::size_t>(ref.column)][ref.node].PushBack(
                 dependent);
    }
    if (!held) {
      // The entry that failed was not added, the ones before it were.
      for (int undo = 0; undo < added - 1; ++undo) {
        const NodeRef ref = refs[static_cast<std::size_t>(undo)];
        columns_[static_cast<std::size_t>(ref.column)][ref.node].EraseOne(
            dependent);
      }
      Remove(reads.first(i), dependent);
      return false;
    }
  }
  return true;
}

void DependencyIndex::Remove(std::span<const CellBox> reads,
                             std::uint32_t dependent) {
  std::array<NodeRef, kMostNodesPerBox> refs{};
  for (const CellBox &box : reads) {
    const int count = Decompose(box, refs);
    for (int k = 0; k < count; ++k) {
      const NodeRef ref = refs[static_cast<std::size_t>(k)];
      columns_[static_cast<std::size_t>(ref.column)][ref.node].EraseOne(
          dependent);
    }
  }
}

std::span<const std::uint32_t> DependencyIndex::Readers(int row, int column,
                                                        int level) const {
  const Tree &tree = columns_[static_cast<std::size_t>(column)];
  if (tree.size() == 0) {
    return {};
  }
  const auto node = (static_cast<std::size_t>(row) + kLeafBase) >> level;
  return tree[node].view();
}

}  // namespace solibre::spreadsheet
// NOLINTEND(cppcoreguidelines-pro-bounds-constant-array-index)
