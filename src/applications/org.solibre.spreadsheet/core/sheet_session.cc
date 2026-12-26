#include "sheet_session.h"

#include <cstddef>
#include <expected>
#include <span>
#include <string_view>
#include <utility>

#include <solibre/memory/memory.h>

#include "address.h"
#include "edit_flow.h"
#include "sheet.h"

// Indices are in range by construction, and the tests run the bounds.
// NOLINTBEGIN(cppcoreguidelines-pro-bounds-constant-array-index)
namespace solibre::spreadsheet {

SheetSession::SheetSession(Sheet sheet, memory::MemoryPort &memory,
                           StepSink &steps)
    : sheet_(std::move(sheet)),
      memory_(&memory),
      steps_(&steps),
      flow_(sheet_, memory) {}

std::expected<void, NoMemory> SheetSession::Load(
    std::span<InputRecord> records) {
  return sheet_.LoadAll(records);
}

std::expected<void, NoMemory> SheetSession::Replace(
    std::span<InputRecord> records) {
  auto fresh = Sheet::Create(*memory_);
  if (!fresh || !fresh->LoadAll(records)) {
    return std::unexpected(NoMemory{});
  }
  // The cells the grid shows now, which the new sheet may empty.
  memory::FallibleVector<int> shown(*memory_);
  for (int index = 0; index < kCells; ++index) {
    if (!sheet_.ShownAt(AddressOfIndex(index)).text().empty() &&
        !shown.PushBack(index)) {
      return std::unexpected(NoMemory{});
    }
  }
  sheet_ = std::move(*fresh);
  for (std::size_t i = 0; i < shown.size(); ++i) {
    const Address cell = AddressOfIndex(shown[i]);
    if (sheet_.ShownAt(cell).text().empty()) {
      SetCellAt(cell);
    }
  }
  SetAllCells();
  return {};
}

void SheetSession::SetAllCells() {
  for (int index = 0; index < kCells; ++index) {
    const Address cell = AddressOfIndex(index);
    if (!sheet_.ShownAt(cell).text().empty()) {
      SetCellAt(cell);
    }
  }
  Refresh();
}

void SheetSession::OnSelected(Address cell) {
  flow_.OnSelected(cell, *this);
  Refresh();
}

void SheetSession::OnStartEdit(Address cell, bool in_bar) {
  flow_.OnStartEdit(cell, in_bar, *this);
}

void SheetSession::OnPending(Address cell, std::string_view text) {
  flow_.OnPending(cell, text, *this);
}

void SheetSession::OnDropped(Address cell) {
  flow_.OnDropped(cell, *this);
  Refresh();
}

void SheetSession::OnOpened(Address cell, bool in_bar) {
  flow_.OnOpened(cell, in_bar, *this);
}

void SheetSession::OnCommit(Address cell, bool after_input,
                            std::string_view text) {
  flow_.OnCommit(cell, after_input, text, *this);
  Refresh();
}

void SheetSession::OnCancel(Address cell) {
  flow_.OnCancel(cell, *this);
  Refresh();
}

void SheetSession::OnClear(Address cell) {
  flow_.OnClear(cell, *this);
  Refresh();
}

void SheetSession::OnPost() { flow_.OnPost(*this); }

void SheetSession::Settle() { flow_.Settle(*this); }

// R23: sets the step's cell back or again, selects it (the worker ignores the
// `Select` when the user moved since) and shows what the swap changed.
void SheetSession::Reverse(PreparedChange &change, Address cell) {
  GiveAgainRefused();
  Swap(change, sheet_);
  SetCells(change.changed(), cell);
  if (ops_ != nullptr) {
    ops_->Select(cell);
  }
  flow_.Selected(cell);
  Refresh();
}

// A change is prepared, kept as its step, then swapped in, so one the sheet
// or the steps can't hold changes nothing (R49).
bool SheetSession::Commit(Address cell, std::string_view text) {
  GiveAgainRefused();
  auto prepared = sheet_.Prepare(cell, text);
  if (!prepared) {
    return false;
  }
  PreparedChange *change = &*prepared;
  // A commit that leaves the input as it was is no step.
  if (!prepared->changed().unchanged) {
    const StepKind kind = text.empty() ? StepKind::kClear : StepKind::kTyping;
    change = steps_->Keep(*prepared, kind, cell);
    if (change == nullptr) {
      return false;
    }
  }
  Swap(*change, sheet_);
  SetCells(change->changed(), cell);
  return true;
}

void SheetSession::ShowAgain(Address cell) { SetCellAt(cell); }

void SheetSession::Select(Address cell) {
  if (ops_ != nullptr) {
    ops_->Select(cell);
  }
}

void SheetSession::OpenEdit(bool in_bar, std::string_view text) {
  if (ops_ != nullptr) {
    ops_->OpenEdit(in_bar, text);
  }
}

void SheetSession::EndEdit() {
  if (ops_ != nullptr) {
    ops_->EndEdit();
  }
}

void SheetSession::Settled(bool ok) {
  if (ops_ != nullptr) {
    ops_->Settled(ok);
  }
}

void SheetSession::RequestPost() {
  if (ops_ != nullptr) {
    ops_->RequestPost();
  }
}

// Sets a cell and remembers whether the grid took it (R49).
void SheetSession::SetCellAt(Address cell) {
  const bool taken = ops_ == nullptr || ops_->SetCell(cell);
  unsigned char &flag = refused_[static_cast<std::size_t>(cell.Index())];
  if (taken == (flag != 0)) {
    refused_count_ += taken ? -1 : 1;
    flag = taken ? 0 : 1;
  }
}

// The committed cell first (R19: its shown text is set even when unchanged),
// then each other cell whose shown text changed.
void SheetSession::SetCells(const Changed &changed, Address first) {
  SetCellAt(first);
  for (std::size_t i = 0; i < changed.shown.size(); ++i) {
    if (!(changed.shown[i] == first)) {
      SetCellAt(changed.shown[i]);
    }
  }
}

// The cells the grid refused go again with the next sets.
void SheetSession::GiveAgainRefused() {
  for (std::size_t i = 0; i < refused_.size() && refused_count_ > 0; ++i) {
    if (refused_[i] != 0) {
      SetCellAt(AddressOfIndex(static_cast<int>(i)));
    }
  }
}

// The address box and the formula bar follow the selection (R18).
void SheetSession::Refresh() {
  if (ops_ == nullptr) {
    return;
  }
  const Address cell = flow_.selected();
  ops_->ShowAddress(cell);
  if (flow_.EditOpen()) {
    return;
  }
  memory::FallibleText text(*memory_);
  if (InputForEdit(sheet_.Input(cell), text)) {
    ops_->ShowBar(text.view());
  }
}

}  // namespace solibre::spreadsheet
// NOLINTEND(cppcoreguidelines-pro-bounds-constant-array-index)
