// A document's session (spreadsheet R18 to R23, R27, R49): owns its
// `DocumentSheet` and `EditFlow`, takes the grid's events, Undo, Redo, a
// settle and a later turn's post, and gives plain operations on the grid: the
// cells to set, the selection, the edit to open or end, the address box and
// the formula bar, the answer to a settle. It keeps each cell the grid
// refused and gives it again with its next sets. Pure: no toolkit type.
#ifndef SOLIBRE_SPREADSHEET_CORE_SHEET_SESSION_H_
#define SOLIBRE_SPREADSHEET_CORE_SHEET_SESSION_H_

#include <array>
#include <expected>
#include <span>
#include <string_view>

#include <solibre/toolkit/memory.h>

#include "address.h"
#include "document_sheet.h"
#include "edit_flow.h"
#include "sheet.h"

// Accessors are named as a plain struct's.
// NOLINTBEGIN(readability-identifier-naming)
namespace solibre::spreadsheet {

/// What the session asks of the window's grid.
class SessionOps {
 public:
  SessionOps() = default;
  SessionOps(const SessionOps &) = delete;
  SessionOps &operator=(const SessionOps &) = delete;
  SessionOps(SessionOps &&) = delete;
  SessionOps &operator=(SessionOps &&) = delete;
  virtual ~SessionOps() = default;

  /// Sets the cell's shown text from the sheet; false when the grid can't
  /// hold it, and the session gives it again with its next sets (R49).
  virtual bool SetCell(Address cell) = 0;
  virtual void Select(Address cell) = 0;
  virtual void OpenEdit(bool in_bar, std::string_view text) = 0;
  virtual void EndEdit() = 0;
  /// The address box (R18).
  virtual void ShowAddress(Address cell) = 0;
  /// The formula bar's text, the selected cell's input (R18), not while an
  /// edit is open.
  virtual void ShowBar(std::string_view text) = 0;
  /// The answer to `Settle`, once, from the event or call that settles it.
  virtual void Settled(bool ok) = 0;
  /// Asks for `SheetSession::OnPost` after the events the grid has sent.
  virtual void RequestPost() = 0;
  /// The sheet's inputs, the undo steps, edited or whether an edit is under
  /// way (so Undo and Redo's enabling) may have changed.
  virtual void Changed() = 0;
};

class SheetSession final : private EditSink {
 public:
  /// A session over `doc`, with its texts built in `memory`.
  SheetSession(DocumentSheet doc, toolkit::MemoryPort &memory);
  SheetSession(const SheetSession &) = delete;
  SheetSession &operator=(const SheetSession &) = delete;
  SheetSession(SheetSession &&) = delete;
  SheetSession &operator=(SheetSession &&) = delete;
  ~SheetSession() override = default;

  /// Gives the operations to `ops`, which must outlive the attachment; with
  /// none attached, operations are dropped and a cell counted taken.
  /// `Detach` before the window's grid goes.
  void Attach(SessionOps &ops) { ops_ = &ops; }
  void Detach() { ops_ = nullptr; }

  /// Fills the sheet from a file (R11), taking the texts; every cell is
  /// evaluated and the document is then as the file has it.
  [[nodiscard]] std::expected<void, NoMemory> Load(
      std::span<InputRecord> records);
  /// Sets every non-empty cell (the window's first transaction), and shows
  /// the selection.
  void SetAllCells();

  // The grid's events, each with its own cell.
  void OnSelected(Address cell);
  void OnStartEdit(Address cell, bool in_bar);
  void OnPending(Address cell, std::string_view text);
  void OnDropped(Address cell);
  void OnOpened(Address cell, bool in_bar);
  void OnCommit(Address cell, bool after_input, std::string_view text);
  void OnCancel(Address cell);
  void OnClear(Address cell);
  /// The post `RequestPost` asked for.
  void OnPost();

  /// R23, enabled by `CanUndo` and `CanRedo`; false when there was nothing
  /// to undo or redo, an edit was open or pending, or there was no memory.
  bool Undo();
  bool Redo();
  [[nodiscard]] bool CanUndo() const { return !flow_.Busy() && doc_.CanUndo(); }
  [[nodiscard]] bool CanRedo() const { return !flow_.Busy() && doc_.CanRedo(); }

  /// R27: answered through `Settled`.
  void Settle();
  [[nodiscard]] bool Edited(bool untitled) const {
    return doc_.Edited(untitled);
  }
  void MarkSaved() { doc_.MarkSaved(); }
  [[nodiscard]] const Sheet &sheet() const { return doc_.sheet(); }
  [[nodiscard]] Address selected() const { return flow_.selected(); }
  /// Whether an edit is open (R21): the edit field and the formula bar then
  /// follow each other.
  [[nodiscard]] bool EditOpen() const { return flow_.EditOpen(); }

 private:
  // EditSink: what the flow asks.
  bool Commit(Address cell, std::string_view text) override;
  void ShowAgain(Address cell) override;
  void Select(Address cell) override;
  void OpenEdit(bool in_bar, std::string_view text) override;
  void EndEdit() override;
  void Settled(bool ok) override;
  void RequestPost() override;

  bool Move(bool redo);
  void SetCellAt(Address cell);
  void SetCells(const Changed &changed, Address first);
  void GiveAgainRefused();
  void Refresh();
  void NoteBusy(bool before);

  DocumentSheet doc_;
  toolkit::MemoryPort *memory_;
  EditFlow flow_;
  SessionOps *ops_ = nullptr;
  // One flag a cell: a cell the grid refused.
  std::array<unsigned char, kCells> refused_{};
  int refused_count_ = 0;
};

}  // namespace solibre::spreadsheet
// NOLINTEND(readability-identifier-naming)

#endif  // SOLIBRE_SPREADSHEET_CORE_SHEET_SESSION_H_
