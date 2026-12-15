// The sheet (spreadsheet R2, R3, R8 to R12, R14, R49): every cell's input,
// parsed formula and value, and the dependency graph. A change builds its new
// cell and every recalculated value aside, then swaps them in, so one that
// can't be held changes nothing (ADR 0019). Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_SHEET_H_
#define SOLIBRE_SPREADSHEET_CORE_SHEET_H_

#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

#include "address.h"
#include "dependency_index.h"
#include "sheet_memory.h"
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
  FallibleText text;
};

/// What a change did.
struct Changed {
  explicit Changed(SheetMemory &memory) : evaluated(memory), shown(memory) {}
  /// The cells evaluated, in order (R10).
  FallibleVector<Address> evaluated;
  /// The cells whose shown text may differ now: the committed cell always,
  /// the others only when their value differs.
  FallibleVector<Address> shown;
  /// The commit left the input as it was.
  bool unchanged = false;
};

class Sheet {
 public:
  /// A sheet of empty cells, or none when its memory isn't there.
  static std::expected<Sheet, NoMemory> Create(SheetMemory &memory);

  Sheet(const Sheet &) = delete;
  Sheet &operator=(const Sheet &) = delete;
  Sheet(Sheet &&) noexcept;
  Sheet &operator=(Sheet &&) noexcept;
  ~Sheet();

  /// Sets a cell's input and recalculates (R10): the cell, then exactly the
  /// cells that depend on it, each once. A commit of the input the cell has
  /// evaluates nothing, but for a formula that was `#ERROR!` because the
  /// sheet's range cells would pass `kMostRangeCells`: that is checked again,
  /// and taken, evaluated, when it now fits, with `unchanged` still true.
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
  [[nodiscard]] SheetMemory &memory() const { return *memory_; }

 private:
  struct StoredValue;
  struct Cell;
  class Recalculation;
  bool Replace(int at, Cell &fresh, Changed &changes);
  static Value ClassValue(const Cell &cell);
  static Value ViewOf(const StoredValue &stored);

  Sheet(SheetMemory &memory, FallibleArray<Cell> cells,
        FallibleArray<std::int32_t> scratch);

  [[nodiscard]] Value Read(int index) const;

  SheetMemory *memory_;
  FallibleArray<Cell> cells_;
  DependencyIndex index_;
  // Four int32 a cell, the recalculation's scratch (see sheet.cc).
  FallibleArray<std::int32_t> scratch_;
  int non_empty_ = 0;
  std::int64_t range_cells_ = 0;
};

}  // namespace solibre::spreadsheet
// NOLINTEND(misc-non-private-member-variables-in-classes,readability-identifier-naming)

#endif  // SOLIBRE_SPREADSHEET_CORE_SHEET_H_
