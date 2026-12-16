// The sheet (spreadsheet R2, R3, R8 to R12, R14, R49, R54): every cell's
// input, parsed formula and value, and the dependency graph. A change is
// prepared apart from the sheet, its new cell and every recalculated value
// built aside, then swapped in, which takes no memory; one that can't be held
// is never swapped in, so changes nothing (ADR 0020). Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_SHEET_H_
#define SOLIBRE_SPREADSHEET_CORE_SHEET_H_

#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

#include <solibre/toolkit/memory.h>

#include "address.h"
#include "dependency_index.h"
#include "shown.h"
#include "value.h"

// Plain data: its members are its interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,readability-identifier-naming)
namespace solibre::spreadsheet {

/// The memory ran out; nothing changed.
struct NoMemory {};

/// The most range cells a sheet's formulas hold in all (R3, Limits).
inline constexpr std::int64_t kMostRangeCells = 2'000'000;

/// A cell's input as read from a file: the sheet takes the text itself.
struct InputRecord {
  Address address;
  toolkit::FallibleText text;
};

/// What a change did.
struct Changed {
  explicit Changed(toolkit::MemoryPort &memory)
      : evaluated(memory), shown(memory) {}
  /// The cells evaluated, in order (R10).
  toolkit::FallibleVector<Address> evaluated;
  /// The cells whose shown text may differ now: the committed cell always,
  /// the others only when their value differs.
  toolkit::FallibleVector<Address> shown;
  /// The commit left the input as it was.
  bool unchanged = false;
};

class PreparedChange;

class Sheet {
 public:
  /// A sheet of empty cells, or none when its memory isn't there.
  static std::expected<Sheet, NoMemory> Create(toolkit::MemoryPort &memory);

  Sheet(const Sheet &) = delete;
  Sheet &operator=(const Sheet &) = delete;
  Sheet(Sheet &&) noexcept;
  Sheet &operator=(Sheet &&) noexcept;
  ~Sheet();

  /// Prepares setting a cell's input (R10, R54): the cell, then exactly the
  /// cells that depend on it, each once, are evaluated aside, and the sheet is
  /// left as it was. A change to the input the cell has evaluates nothing,
  /// but for a formula that was `#ERROR!` because the sheet's range cells
  /// would pass `kMostRangeCells`: that is checked again, and taken,
  /// evaluated, when it now fits, with `unchanged` still true. `NoMemory`
  /// when it can't be held. Swap the change in with `Swap`; the change
  /// is only good for the sheet as it is now, or as the swaps before it left
  /// it.
  [[nodiscard]] std::expected<PreparedChange, NoMemory> Prepare(
      Address address, std::string_view input);
  /// Prepares and swaps in a change at once, for a change that is not undone.
  /// `NoMemory`, changing nothing, when it can't be held.
  [[nodiscard]] std::expected<Changed, NoMemory> Commit(Address address,
                                                        std::string_view input);
  /// Commits an empty input.
  [[nodiscard]] std::expected<Changed, NoMemory> Clear(Address address);
  /// Fills a sheet no commit was made to from a file's cells, in the order
  /// they were read, taking each text, and evaluates every cell once, in
  /// dependency order (R11). On failure the sheet is to be dropped.
  [[nodiscard]] std::expected<void, NoMemory> LoadAll(
      std::span<InputRecord> records);

  [[nodiscard]] std::string_view Input(Address address) const;
  /// The cell's value, its text alive until the next change.
  [[nodiscard]] Value ValueAt(Address address) const;
  /// What the cell shows (R14), which takes no memory.
  [[nodiscard]] Shown ShownAt(Address address) const;
  /// The number of cells whose input isn't empty.
  [[nodiscard]] int NonEmpty() const { return non_empty_; }
  /// The range cells of the sheet's formulas, none counted for a formula
  /// that is `#ERROR!` for being past the limit.
  [[nodiscard]] std::int64_t RangeCells() const { return range_cells_; }
  [[nodiscard]] toolkit::MemoryPort &memory() const { return *memory_; }

 private:
  friend class PreparedChange;
  friend void Swap(PreparedChange &change, Sheet &sheet) noexcept;

  struct StoredValue;
  struct Cell;
  class Recalculation;
  std::expected<PreparedChange, NoMemory> Stage(int at, Cell fresh,
                                                Changed changes);
  static std::expected<PreparedChange, NoMemory> NothingToSwap(Address address,
                                                               Changed changes);
  static Value ClassValue(const Cell &cell);
  static Value ViewOf(const StoredValue &stored);

  Sheet(toolkit::MemoryPort &memory, toolkit::FallibleArray<Cell> cells,
        toolkit::FallibleArray<std::int32_t> scratch);

  [[nodiscard]] Value Read(int index) const;

  toolkit::MemoryPort *memory_;
  toolkit::FallibleArray<Cell> cells_;
  DependencyIndex index_;
  // Four int32 a cell, the recalculation's scratch (see sheet.cc).
  toolkit::FallibleArray<std::int32_t> scratch_;
  int non_empty_ = 0;
  std::int64_t range_cells_ = 0;
};

/// A change to a sheet, prepared apart from it: the new cell, the values it
/// recalculates, and what it counts. It holds its memory through the sheet's
/// port and names nothing inside a live sheet, so dropping it unrun, in any
/// order with the sheet, is safe.
class PreparedChange {
 public:
  PreparedChange(const PreparedChange &) = delete;
  PreparedChange &operator=(const PreparedChange &) = delete;
  PreparedChange(PreparedChange &&) noexcept;
  PreparedChange &operator=(PreparedChange &&) noexcept;
  ~PreparedChange();

  /// The cells evaluated and the cells to show again: the same going and
  /// coming back.
  [[nodiscard]] const Changed &changed() const { return changed_; }

 private:
  friend class Sheet;
  friend void Swap(PreparedChange &change, Sheet &sheet) noexcept;

  explicit PreparedChange(Changed changed);

  Changed changed_;
  // The cell at `at_`, or none for a change that changes nothing. After a
  // swap it holds the cell it displaced.
  toolkit::FallibleArray<Sheet::Cell> cell_;
  int at_ = 0;
  // The cells recalculated, and each one's value aside, in the same places;
  // after a swap the values displaced.
  toolkit::FallibleVector<int> cells_;
  toolkit::FallibleArray<Sheet::StoredValue> values_;
  // What the swap adds to the sheet's counts; negated by each swap.
  int non_empty_delta_ = 0;
  std::int64_t range_cells_delta_ = 0;
};

/// Swaps `change` into `sheet`, which it was prepared for, as it is now or as
/// the swaps before it left it, or swaps it out again if it is in: what it
/// displaces stays in `change`. Takes no memory, and fails never.
void Swap(PreparedChange &change, Sheet &sheet) noexcept;

}  // namespace solibre::spreadsheet
// NOLINTEND(misc-non-private-member-variables-in-classes,readability-identifier-naming)

#endif  // SOLIBRE_SPREADSHEET_CORE_SHEET_H_
