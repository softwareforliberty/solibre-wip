// A document's sheet, its undo steps and what was saved (spreadsheet R20 to
// R23, R27, R49): each change either happens whole, with its step and its
// edited state, or changes nothing. Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_DOCUMENT_SHEET_H_
#define SOLIBRE_SPREADSHEET_CORE_DOCUMENT_SHEET_H_

#include <expected>
#include <span>
#include <string_view>
#include <utility>

#include <solibre/toolkit/memory.h>

#include "address.h"
#include "saved.h"
#include "sheet.h"
#include "sheet_undo.h"

// Plain data: its members are its interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,readability-identifier-naming)
namespace solibre::spreadsheet {

/// What an undo or redo did: the cell it set and what that changed. `done` is
/// false when there was nothing to undo or redo.
struct Applied {
  explicit Applied(toolkit::MemoryPort &memory) : changed(memory) {}
  bool done = false;
  Address address;
  Changed changed;
};

class DocumentSheet {
 public:
  static std::expected<DocumentSheet, NoMemory> Create(
      toolkit::MemoryPort &memory);

  /// Fills a new document's sheet from a file's cells, taking their texts and
  /// evaluating every cell once (R11); the document is then as the file has
  /// it, with no steps.
  [[nodiscard]] std::expected<void, NoMemory> Load(
      std::span<InputRecord> records);

  /// A commit or, with an empty input, a clear (R20, R22): one undo step when
  /// the input changes, and none, with edited as it was, when it doesn't.
  [[nodiscard]] std::expected<Changed, NoMemory> Commit(Address address,
                                                        std::string_view input);
  /// R23: sets the cell of the step back, or again, and recalculates.
  [[nodiscard]] std::expected<Applied, NoMemory> Undo();
  [[nodiscard]] std::expected<Applied, NoMemory> Redo();

  [[nodiscard]] bool CanUndo() const { return undo_.CanUndo(); }
  [[nodiscard]] bool CanRedo() const { return undo_.CanRedo(); }
  /// R27: an untitled document is edited while any cell isn't empty, any
  /// other while its inputs differ from the file's as last read or saved.
  [[nodiscard]] bool Edited(bool untitled) const {
    return untitled ? sheet_.NonEmpty() != 0 : saved_.Differing() != 0;
  }
  /// The file now holds the sheet; the steps are kept.
  void MarkSaved() { saved_.MarkSaved(); }

  [[nodiscard]] const Sheet &sheet() const { return sheet_; }

 private:
  DocumentSheet(Sheet sheet, SheetUndo undo, Saved saved)
      : sheet_(std::move(sheet)),
        undo_(std::move(undo)),
        saved_(std::move(saved)) {}

  std::expected<Applied, NoMemory> Apply(bool redo);

  // Sets a cell's input through the sheet, keeping `saved_` in step; on
  // failure everything is as it was.
  std::expected<Changed, NoMemory> Set(Address address, std::string_view input);

  Sheet sheet_;
  SheetUndo undo_;
  Saved saved_;
};

}  // namespace solibre::spreadsheet
// NOLINTEND(misc-non-private-member-variables-in-classes,readability-identifier-naming)

#endif  // SOLIBRE_SPREADSHEET_CORE_DOCUMENT_SHEET_H_
