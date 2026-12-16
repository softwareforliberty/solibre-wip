#include "sheet_undo.h"

#include <cstddef>
#include <expected>
#include <optional>
#include <string_view>
#include <utility>

#include <solibre/toolkit/memory.h>

#include "address.h"

namespace solibre::spreadsheet {

std::expected<SheetUndo, bool> SheetUndo::Create(toolkit::MemoryPort &memory) {
  toolkit::FallibleArray<UndoStep> steps;
  if (!steps.Build(memory, kMostUndoSteps,
                   [&memory](std::size_t) { return UndoStep(memory); })) {
    return std::unexpected(false);
  }
  return SheetUndo(memory, std::move(steps));
}

std::optional<UndoStep> SheetUndo::Prepare(Address address,
                                           std::string_view before,
                                           std::string_view after) const {
  UndoStep step(*memory_);
  step.address = address;
  if (!step.before.Assign(before) || !step.after.Assign(after)) {
    return std::nullopt;
  }
  return step;
}

void SheetUndo::Push(UndoStep step) {
  if (applied_ == kMostUndoSteps) {
    first_ = (first_ + 1) % kMostUndoSteps;
    --applied_;
  }
  count_ = applied_ + 1;  // every redo is dropped
  At(applied_) = std::move(step);
  ++applied_;
}

std::optional<UndoAction> SheetUndo::NextUndo() const {
  if (applied_ == 0) {
    return std::nullopt;
  }
  const UndoStep &step = At(applied_ - 1);
  return UndoAction{step.address, step.before.view()};
}

std::optional<UndoAction> SheetUndo::NextRedo() const {
  if (applied_ == count_) {
    return std::nullopt;
  }
  const UndoStep &step = At(applied_);
  return UndoAction{step.address, step.after.view()};
}

}  // namespace solibre::spreadsheet
