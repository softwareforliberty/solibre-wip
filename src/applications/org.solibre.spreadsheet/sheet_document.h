// One sheet as the toolkit's `Document` (spreadsheet R11, R23, R26, R27, R29,
// R30): it owns the sheet's session and its window, reads and writes CSV, and
// answers the document layer's settles, and keeps each change as a step of
// the document's undo stack (R54).
#ifndef SOLIBRE_SPREADSHEET_SHEET_DOCUMENT_H_
#define SOLIBRE_SPREADSHEET_SHEET_DOCUMENT_H_

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>

#include <solibre/app-framework/document.h>
#include <solibre/app-framework/document_files.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
#include <solibre/undo/error.h>
#include <solibre/undo/undo_stack.h>

#include "core/address.h"
#include "core/csv.h"
#include "core/sheet.h"
#include "core/sheet_session.h"
#include "sheet_window.h"

namespace solibre::spreadsheet {

struct SheetReversal;

class SheetDocument final : public appframework::Document, private StepSink {
 public:
  /// A document of `application`, which is connected, whose sheet is built in
  /// `memory`. Both outlive it.
  SheetDocument(toolkit::Application &application, memory::MemoryPort &memory);
  SheetDocument(const SheetDocument &) = delete;
  SheetDocument &operator=(const SheetDocument &) = delete;
  SheetDocument(SheetDocument &&) = delete;
  SheetDocument &operator=(SheetDocument &&) = delete;
  ~SheetDocument() override;

  /// Reads `bytes` as CSV (R28): Not text before Too big, and No memory when
  /// the sheet can't be held. The cells are staged for `Show`; on a shown
  /// document they replace the sheet at once, the grid told, and no step is
  /// touched (file-tracking R33).
  [[nodiscard]] std::expected<void, appframework::Refusal> Read(
      appframework::FileBytes bytes) override;
  /// Loads the staged cells and evaluates every one (R11), then makes the
  /// window, which sets them in its first transaction; `kNoMemory` when the
  /// sheet can't be held, else the display's refusal.
  [[nodiscard]] std::expected<std::reference_wrapper<toolkit::Window>,
                              toolkit::Error>
  Show(const std::string &title) override;
  /// The sheet as CSV (R30), a copy the chunks own.
  [[nodiscard]] appframework::Chunks Write() override;
  /// Ends an open edit as a commit (R27), then calls `done`, from the loop.
  void Settle(std::function<void(bool done)> done) override;
  /// Undo and Redo do nothing while an edit is open or pending (R23).
  std::expected<void, undo::Error> Undo() override;
  std::expected<void, undo::Error> Redo() override;

 private:
  friend struct SheetReversal;

  [[nodiscard]] bool EnsureSession();
  /// The one place that replaces a sheet's cells: its steps are removed
  /// first, as they name the sheet as it was, and the new cells are the
  /// file's, so the stack is clean (R54).
  [[nodiscard]] bool ReplaceSheet(std::span<InputRecord> records);
  void Settled(bool ok);
  // StepSink: the change as a step of the stack, holding it in memory of the
  // document's port.
  PreparedChange *Keep(PreparedChange &change, StepKind kind,
                       Address cell) override;
  /// What a step's reversal does: swaps its change, then registers itself as
  /// the opposite step, taking no memory but its held room (R49).
  undo::UndoResult Reverse(SheetReversal &step);

  toolkit::Application *application_;
  memory::MemoryPort *memory_;
  std::unique_ptr<SheetSession> session_;
  std::optional<Records> staged_;
  // The window goes before the session it asks.
  std::unique_ptr<SheetWindow> window_;
  std::function<void(bool)> settling_;
};

}  // namespace solibre::spreadsheet

#endif  // SOLIBRE_SPREADSHEET_SHEET_DOCUMENT_H_
