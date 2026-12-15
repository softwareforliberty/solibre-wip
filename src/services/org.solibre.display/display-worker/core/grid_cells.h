// A grid's cells in the worker (spreadsheet R33): `GridGroup` keeps a
// transaction's cell sets as they arrive, and `GridCells` holds each set
// cell's shown text and kind, sparse, applying a group whole or not at all.
// Every allocation goes through the `RopeAllocator` both are given, never a
// `std::` container, so one that fails refuses a group instead of ending the
// worker. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_GRID_CELLS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_GRID_CELLS_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "protocol/app.h"
#include "scene/grid_geometry.h"
#include "scene/text_rope.h"

namespace solibre::display {

/// One cell of a group: its place, kind and shown text, an empty text
/// clearing the cell.
struct CellSet {
  std::uint32_t row = 0;
  std::uint32_t column = 0;
  protocol::app::CellKind kind = protocol::app::CellKind::kStart;
  std::string_view text;
};

/// Whether `text` is a finite number in Number syntax (spreadsheet
/// Definitions): an optional sign, digits with at most one `.` among or before
/// them and at least one digit, then optionally `e` or `E`, an optional sign
/// and digits; nothing else. A number whose nearest double is infinite is not
/// finite.
[[nodiscard]] bool IsNumberText(std::string_view text);

/// The cell sets of one transaction, each copied into memory of the
/// allocator as it arrives. A set the allocator has no memory for marks the
/// group refused: it takes no more and is never applied.
class GridGroup {
 public:
  /// A group whose memory comes from `allocator`, which outlives it.
  explicit GridGroup(scene::RopeAllocator &allocator)
      : allocator_(&allocator) {}
  GridGroup(const GridGroup &) = delete;
  GridGroup &operator=(const GridGroup &) = delete;
  GridGroup(GridGroup &&) = delete;
  GridGroup &operator=(GridGroup &&) = delete;
  ~GridGroup() { Clear(); }

  /// Keeps `set` after those kept. False, and the group refused, when there
  /// is no memory for it, or already when it was refused.
  [[nodiscard]] bool Add(const CellSet &set);

  /// Drops the kept sets of cells at or past `rows` or `columns`.
  void DropPast(std::uint32_t rows, std::uint32_t columns);

  /// Gives back everything kept, and un-refuses the group.
  void Clear();

  [[nodiscard]] bool Refused() const { return refused_; }
  [[nodiscard]] std::size_t Size() const { return count_; }
  /// The cells the kept sets are of, in order.
  [[nodiscard]] std::vector<scene::CellPos> Cells() const;

 private:
  friend class GridCells;

  /// A kept set; `text` is `length` bytes from the allocator, or null.
  struct Entry {
    std::uint32_t row = 0;
    std::uint32_t column = 0;
    protocol::app::CellKind kind = protocol::app::CellKind::kStart;
    char *text = nullptr;
    std::uint32_t length = 0;
  };

  /// Room for one more entry; false when there is no memory.
  [[nodiscard]] bool Reserve();
  /// Gives back the texts, keeping the array.
  void FreeTexts();

  scene::RopeAllocator *allocator_;
  Entry *entries_ = nullptr;
  std::size_t count_ = 0;
  std::size_t capacity_ = 0;
  bool refused_ = false;
};

/// The shown text and kind of each set cell of a grid.
class GridCells {
 public:
  /// A cell as held; the view lasts until the cell is next set or the grid
  /// resized.
  struct Held {
    protocol::app::CellKind kind = protocol::app::CellKind::kStart;
    std::string_view text;
  };

  /// A table whose memory comes from `allocator`, which outlives it. The
  /// groups applied to it use the same allocator.
  explicit GridCells(scene::RopeAllocator &allocator)
      : allocator_(&allocator) {}
  GridCells(const GridCells &) = delete;
  GridCells &operator=(const GridCells &) = delete;
  GridCells(GridCells &&) = delete;
  GridCells &operator=(GridCells &&) = delete;
  ~GridCells();

  /// Sets every cell of `group`, a later set of a cell over an earlier, and
  /// takes the group's texts as they are; the group is empty after. False,
  /// changing nothing and leaving the group as it was, when the group is
  /// refused or the table can't grow. The only allocation is the table's
  /// growth.
  [[nodiscard]] bool Apply(GridGroup &group);

  /// Drops the cells at or past `rows` or `columns`, in place, allocating
  /// nothing.
  void Resize(std::uint32_t rows, std::uint32_t columns);

  /// The cell as held, or nothing for an unset one.
  [[nodiscard]] std::optional<Held> At(scene::CellPos cell) const;

  /// The cells held, and the bytes of their texts.
  [[nodiscard]] std::size_t Size() const { return live_; }
  [[nodiscard]] std::size_t Bytes() const { return bytes_; }

 private:
  /// A slot of the open-addressed table.
  struct Slot {
    std::uint64_t key = 0;
    char *text = nullptr;
    std::uint32_t length = 0;
    protocol::app::CellKind kind = protocol::app::CellKind::kStart;
  };

  /// Room for `inserts` more cells at a load of at most a half, by a new
  /// table the cells move into; nothing changes when there is no memory.
  [[nodiscard]] bool Grow(std::size_t inserts);
  /// The slot of `key`, or `capacity_` for none.
  [[nodiscard]] std::size_t Find(std::uint64_t key) const;
  /// Holds the cell, taking its text; there is room by `Grow`.
  void Put(std::uint64_t key, char *text, std::uint32_t length,
           protocol::app::CellKind kind);
  /// Drops the cell of `key`, if held.
  void Clear(std::uint64_t key);
  /// Turns slot `at`, which holds a cell, into a tombstone.
  void Erase(std::size_t at);

  scene::RopeAllocator *allocator_;
  Slot *slots_ = nullptr;
  /// A power of two, or 0 before the first cell.
  std::size_t capacity_ = 0;
  /// Slots holding a cell or a tombstone.
  std::size_t used_ = 0;
  std::size_t live_ = 0;
  std::size_t bytes_ = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_GRID_CELLS_H_
