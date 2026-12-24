// The toolkit's copy of one grid's cells (spreadsheet R33, R49): each cell's
// shown text and kind as the app last set it, the cells changed since the last
// group went, and the group that waits for the worker's answer. Pure: every
// allocation goes through the `MemoryPort` it is given, so a failure is
// `kNoMemory` with the copy as it was.
#ifndef SOLIBRE_TOOLKIT_CORE_GRID_COPY_H_
#define SOLIBRE_TOOLKIT_CORE_GRID_COPY_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>

#include <solibre/memory/memory.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "rope_memory.h"
#include "scene/limits.h"
#include "scene/text_rope.h"

namespace solibre::toolkit::detail {

/// The most bytes of a cell's shown text, and of an edit's text, and the most
/// rows and columns of a grid (spreadsheet Limits).
inline constexpr std::size_t kMaxShownBytes = display::scene::kMaxCellTextBytes;
inline constexpr std::size_t kMaxEditBytes = display::scene::kMaxGridEditBytes;
inline constexpr std::uint32_t kMaxRows = display::scene::kMaxGridRows;
inline constexpr std::uint32_t kMaxColumns = display::scene::kMaxGridColumns;

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// One cell as the copy holds it.
struct CopiedCell {
  Cell cell;
  CellKind kind = CellKind::kStart;
  /// The shown text; empty for a cell that is clear.
  display::scene::TextRope text;
  /// Whether the cell waits to be sent.
  bool changed = false;
};

/// One cell as a `set-cells` carries it.
struct GroupCell {
  Cell cell;
  CellKind kind = CellKind::kStart;
  /// The shown text, shared with the copy's, not copied; empty to clear.
  display::scene::TextRope text;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The cells changed since the last group, in row then column order, as the
/// `set-cells` that carry them: each set at most 256 cells and 8,192 bytes of
/// text, a cell of more than that alone in its set.
class CellGroup {
 public:
  CellGroup(memory::FallibleVector<GroupCell> cells,
            memory::FallibleVector<std::size_t> ends)
      : cells_(std::move(cells)), ends_(std::move(ends)) {}

  [[nodiscard]] std::span<const GroupCell> Cells() const {
    return cells_.view();
  }
  [[nodiscard]] std::size_t SetCount() const { return ends_.size(); }
  /// The cells of set `index`, which is below `SetCount()`.
  [[nodiscard]] std::span<const GroupCell> SetCells(std::size_t index) const {
    const std::size_t start = index == 0 ? 0 : ends_[index - 1];
    return cells_.view().subspan(start, ends_[index] - start);
  }

 private:
  memory::FallibleVector<GroupCell> cells_;
  memory::FallibleVector<std::size_t> ends_;
};

class GridCopy {
 public:
  /// An empty copy whose memory comes from `memory`, which outlives it.
  explicit GridCopy(memory::MemoryPort &memory = memory::HeapMemory());

  /// Holds `text` of `kind` for `cell`, marking it changed, an equal one
  /// included; an empty text clears it. `kTextInvalid` for bytes that are not
  /// UTF-8 text, or a `kNumber` text that is not a finite number in Number
  /// syntax; `kNoMemory` when it cannot be held. Nothing changes then.
  [[nodiscard]] std::expected<void, Error> Set(Cell cell, std::string_view text,
                                               CellKind kind);
  /// Drops the cells at or past `rows` or `columns`.
  void Resize(std::uint32_t rows, std::uint32_t columns);
  /// The cell as held, or null when it is clear.
  [[nodiscard]] const CopiedCell *At(Cell cell) const;

  /// Whether a group waits to be sent: cells changed and none outstanding.
  [[nodiscard]] bool HasUnsent() const { return !outstanding_ && HasChanges(); }
  /// Whether cells changed since the last group was taken, one outstanding
  /// or not.
  [[nodiscard]] bool HasChanges() const {
    return all_changed_ || !changed_.empty();
  }
  /// The changed cells as a group, which becomes the outstanding one: none
  /// when one is outstanding already or nothing changed. `kNoMemory` builds
  /// nothing and keeps every cell changed, for the next group.
  [[nodiscard]] std::expected<std::optional<CellGroup>, Error> TakeGroup();
  /// The worker answered the outstanding group, `refused` or not; a refusal
  /// marks its cells changed again, as the app last set them. False, and
  /// nothing changes, when none was outstanding.
  bool Answered(bool refused);
  /// A new session: the worker knows nothing, so every cell is changed and
  /// nothing is outstanding. By a flag: it allocates nothing.
  void Replay();

 private:
  // Makes room to hold a cell and to flag it changed, when it needs either.
  [[nodiscard]] bool MakeRoom(bool exists, bool flagged);
  // Makes the group's cells of those that wait; false when it cannot.
  [[nodiscard]] bool Collect(memory::FallibleVector<GroupCell> &cells);
  // The index of the first cell not before `cell`.
  [[nodiscard]] std::size_t Find(Cell cell) const;

  // The ropes' memory comes first, so that it outlives them.
  memory::MemoryPort *memory_;
  RopeMemory rope_memory_;
  // Sorted by cell.
  memory::FallibleVector<CopiedCell> cells_;
  // The cells flagged changed, in the order they changed, and those of the
  // outstanding group.
  memory::FallibleVector<Cell> changed_;
  memory::FallibleVector<Cell> sent_;
  bool outstanding_ = false;
  // Every cell with a text is changed, as after `Replay`.
  bool all_changed_ = false;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_GRID_COPY_H_
