#include "document_sheet.h"

#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include <solibre/toolkit/memory.h>

#include "address.h"
#include "saved.h"
#include "sheet.h"
#include "sheet_undo.h"

namespace solibre::spreadsheet {

std::expected<DocumentSheet, NoMemory> DocumentSheet::Create(
    toolkit::MemoryPort &memory) {
  auto sheet = Sheet::Create(memory);
  auto undo = SheetUndo::Create(memory);
  auto saved = Saved::Create(memory);
  if (!sheet || !undo || !saved) {
    return std::unexpected(NoMemory{});
  }
  return DocumentSheet(std::move(*sheet), std::move(*undo), std::move(*saved));
}

std::expected<void, NoMemory> DocumentSheet::Load(
    std::span<InputRecord> records) {
  return sheet_.LoadAll(records);
}

std::expected<Changed, NoMemory> DocumentSheet::Set(Address address,
                                                    std::string_view input) {
  const std::string_view before = sheet_.Input(address);
  // The input as it was stays valid while the sheet can't take the new one.
  if (!saved_.Hold(address, before)) {
    return std::unexpected(NoMemory{});
  }
  auto changed = sheet_.Commit(address, input);
  saved_.Changed(address, changed ? sheet_.Input(address) : before);
  return changed;
}

std::expected<Changed, NoMemory> DocumentSheet::Commit(Address address,
                                                       std::string_view input) {
  if (sheet_.Input(address) == input) {
    // No step, and edited as it was; the sheet may still check R3's limit.
    return sheet_.Commit(address, input);
  }
  std::optional<UndoStep> step =
      undo_.Prepare(address, sheet_.Input(address), input);
  if (!step.has_value()) {
    return std::unexpected(NoMemory{});
  }
  auto changed = Set(address, input);
  if (changed) {
    undo_.Push(std::move(*step));
  }
  return changed;
}

std::expected<Applied, NoMemory> DocumentSheet::Apply(bool redo) {
  Applied applied(sheet_.memory());
  const std::optional<UndoAction> action =
      redo ? undo_.NextRedo() : undo_.NextUndo();
  if (!action.has_value()) {
    return applied;
  }
  auto changed = Set(action->address, action->input);
  if (!changed) {
    return std::unexpected(NoMemory{});
  }
  if (redo) {
    undo_.Redone();
  } else {
    undo_.Undone();
  }
  applied.done = true;
  applied.address = action->address;
  applied.changed = std::move(*changed);
  return applied;
}

std::expected<Applied, NoMemory> DocumentSheet::Undo() { return Apply(false); }

std::expected<Applied, NoMemory> DocumentSheet::Redo() { return Apply(true); }

}  // namespace solibre::spreadsheet
