#include "sheet_session.h"

#include <cstddef>
#include <expected>
#include <span>
#include <string_view>
#include <utility>

#include <solibre/toolkit/memory.h>

#include "address.h"
#include "document_sheet.h"
#include "edit_flow.h"
#include "sheet.h"

// Indices are in range by construction, and the tests run the bounds.
// NOLINTBEGIN(cppcoreguidelines-pro-bounds-constant-array-index)
namespace solibre::spreadsheet {

SheetSession::SheetSession(DocumentSheet doc, toolkit::MemoryPort &memory)
    : doc_(std::move(doc)), memory_(&memory), flow_(doc_.sheet(), memory) {}

std::expected<void, NoMemory> SheetSession::Load(
    std::span<InputRecord> records) {
  return doc_.Load(records);
}

void SheetSession::SetAllCells() {
  for (int index = 0; index < kCells; ++index) {
    const Address cell = AddressOfIndex(index);
    if (!doc_.sheet().ShownAt(cell).text().empty()) {
      SetCellAt(cell);
    }
  }
  Refresh();
}

void SheetSession::OnSelected(Address cell) {
  const bool busy = flow_.Busy();
  flow_.OnSelected(cell, *this);
  Refresh();
  NoteBusy(busy);
}

void SheetSession::OnStartEdit(Address cell, bool in_bar) {
  const bool busy = flow_.Busy();
  flow_.OnStartEdit(cell, in_bar, *this);
  NoteBusy(busy);
}

void SheetSession::OnPending(Address cell, std::string_view text) {
  const bool busy = flow_.Busy();
  flow_.OnPending(cell, text, *this);
  NoteBusy(busy);
}

void SheetSession::OnDropped(Address cell) {
  const bool busy = flow_.Busy();
  flow_.OnDropped(cell, *this);
  Refresh();
  NoteBusy(busy);
}

void SheetSession::OnOpened(Address cell, bool in_bar) {
  const bool busy = flow_.Busy();
  flow_.OnOpened(cell, in_bar, *this);
  NoteBusy(busy);
}

void SheetSession::OnCommit(Address cell, bool after_input,
                            std::string_view text) {
  const bool busy = flow_.Busy();
  flow_.OnCommit(cell, after_input, text, *this);
  Refresh();
  NoteBusy(busy);
}

void SheetSession::OnCancel(Address cell) {
  const bool busy = flow_.Busy();
  flow_.OnCancel(cell, *this);
  Refresh();
  NoteBusy(busy);
}

void SheetSession::OnClear(Address cell) {
  const bool busy = flow_.Busy();
  flow_.OnClear(cell, *this);
  Refresh();
  NoteBusy(busy);
}

void SheetSession::OnPost() {
  const bool busy = flow_.Busy();
  flow_.OnPost(*this);
  NoteBusy(busy);
}

void SheetSession::Settle() {
  const bool busy = flow_.Busy();
  flow_.Settle(*this);
  NoteBusy(busy);
}

// R23: Undo and Redo are enabled only while no edit is open, asked or
// pending, so the owner is told whenever that changes.
void SheetSession::NoteBusy(bool before) {
  if (flow_.Busy() != before && ops_ != nullptr) {
    ops_->Changed();
  }
}

bool SheetSession::Undo() { return Move(false); }

bool SheetSession::Redo() { return Move(true); }

// R23: sets the step's cell back or again, selects it (the worker ignores the
// `Select` when the user moved since) and recalculates.
bool SheetSession::Move(bool redo) {
  if (flow_.Busy()) {
    return false;
  }
  GiveAgainRefused();
  const auto applied = redo ? doc_.Redo() : doc_.Undo();
  if (!applied || !applied->done) {
    return false;
  }
  SetCells(applied->changed, applied->address);
  if (ops_ != nullptr) {
    ops_->Select(applied->address);
  }
  flow_.Selected(applied->address);
  Refresh();
  if (ops_ != nullptr) {
    ops_->Changed();
  }
  return true;
}

bool SheetSession::Commit(Address cell, std::string_view text) {
  GiveAgainRefused();
  const auto changed = doc_.Commit(cell, text);
  if (!changed) {
    return false;
  }
  SetCells(*changed, cell);
  if (ops_ != nullptr) {
    ops_->Changed();
  }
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
  toolkit::FallibleText text(*memory_);
  if (InputForEdit(doc_.sheet().Input(cell), text)) {
    ops_->ShowBar(text.view());
  }
}

}  // namespace solibre::spreadsheet
// NOLINTEND(cppcoreguidelines-pro-bounds-constant-array-index)
