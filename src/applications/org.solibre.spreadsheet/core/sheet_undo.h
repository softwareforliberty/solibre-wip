// A document's undo steps (spreadsheet R23): a cell's input before and after,
// at most 100, the oldest dropped. Its own, as the worker's `UndoHistory` is
// about carets inside one text. Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_SHEET_UNDO_H_
#define SOLIBRE_SPREADSHEET_CORE_SHEET_UNDO_H_

#include <cstddef>
#include <expected>
#include <optional>
#include <string_view>

#include <solibre/toolkit/memory.h>

#include "address.h"

// Plain data: its members are its interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
namespace solibre::spreadsheet {

/// The most steps a document keeps (Limits).
inline constexpr std::size_t kMostUndoSteps = 100;

/// One commit or clear that changed a cell.
struct UndoStep {
  explicit UndoStep(toolkit::MemoryPort &memory)
      : before(memory), after(memory) {}
  Address address;
  toolkit::FallibleText before;
  toolkit::FallibleText after;
};

/// What an undo or redo asks of the sheet: set `address` to `input`, which
/// lives as long as the step does.
struct UndoAction {
  Address address;
  std::string_view input;
};

class SheetUndo {
 public:
  /// An empty history, or none when there is no memory.
  static std::expected<SheetUndo, bool> Create(toolkit::MemoryPort &memory);

  /// A step built aside, none when there is no memory; `Push` then adds it
  /// without failing, so a commit holds its step before it changes anything.
  [[nodiscard]] std::optional<UndoStep> Prepare(Address address,
                                                std::string_view before,
                                                std::string_view after) const;
  /// Adds a step after the last one applied, dropping every redo and, past
  /// 100 steps, the oldest.
  void Push(UndoStep step);

  [[nodiscard]] bool CanUndo() const { return applied_ > 0; }
  [[nodiscard]] bool CanRedo() const { return applied_ < count_; }
  /// What to undo or redo next. The history moves only by `Undone` or
  /// `Redone`, once the sheet has taken the action.
  [[nodiscard]] std::optional<UndoAction> NextUndo() const;
  [[nodiscard]] std::optional<UndoAction> NextRedo() const;
  void Undone() { --applied_; }
  void Redone() { ++applied_; }

 private:
  SheetUndo(toolkit::MemoryPort &memory, toolkit::FallibleArray<UndoStep> steps)
      : memory_(&memory), steps_(std::move(steps)) {}

  // The `n`th step from the oldest kept.
  UndoStep &At(std::size_t n) { return steps_[(first_ + n) % kMostUndoSteps]; }
  [[nodiscard]] const UndoStep &At(std::size_t n) const {
    return steps_[(first_ + n) % kMostUndoSteps];
  }

  toolkit::MemoryPort *memory_;
  toolkit::FallibleArray<UndoStep> steps_;
  std::size_t first_ = 0;
  std::size_t count_ = 0;
  std::size_t applied_ = 0;
};

}  // namespace solibre::spreadsheet
// NOLINTEND(misc-non-private-member-variables-in-classes)

#endif  // SOLIBRE_SPREADSHEET_CORE_SHEET_UNDO_H_
