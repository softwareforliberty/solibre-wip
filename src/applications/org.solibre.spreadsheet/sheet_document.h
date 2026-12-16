// One sheet as the toolkit's `Document` (spreadsheet R11, R23, R26, R27, R29,
// R30): it owns the sheet's session and its window, reads and writes CSV, and
// answers the document layer's settles and undo calls.
#ifndef SOLIBRE_SPREADSHEET_SHEET_DOCUMENT_H_
#define SOLIBRE_SPREADSHEET_SHEET_DOCUMENT_H_

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/memory.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "core/csv.h"
#include "core/sheet_session.h"
#include "sheet_window.h"

namespace solibre::spreadsheet {

class SheetDocument final : public toolkit::Document {
 public:
  /// A document of `application`, which is connected, whose sheet is built in
  /// `memory`. Both outlive it.
  SheetDocument(toolkit::Application &application, toolkit::MemoryPort &memory);
  SheetDocument(const SheetDocument &) = delete;
  SheetDocument &operator=(const SheetDocument &) = delete;
  SheetDocument(SheetDocument &&) = delete;
  SheetDocument &operator=(SheetDocument &&) = delete;
  ~SheetDocument() override;

  /// Reads `bytes` as CSV (R28): Not text before Too big, and No memory when
  /// the sheet can't be held. The cells are staged for `Show`.
  [[nodiscard]] std::expected<void, toolkit::Refusal> Read(
      toolkit::FileBytes bytes) override;
  /// Loads the staged cells and evaluates every one (R11), then makes the
  /// window, which sets them in its first transaction; `kNoMemory` when the
  /// sheet can't be held, else the display's refusal.
  [[nodiscard]] std::expected<std::reference_wrapper<toolkit::Window>,
                              toolkit::Error>
  Show(const std::string &title) override;
  /// The sheet as CSV (R30), a copy the chunks own.
  [[nodiscard]] toolkit::TextChunks Write() override;
  /// The file now holds the sheet.
  void Saved() override;
  /// Ends an open edit as a commit (R27), then calls `done`, from the loop.
  void Settle(std::function<void(bool done)> done) override;
  /// Whether there is a step to undo, none while an edit is open or pending.
  [[nodiscard]] bool CanUndo() const override;
  /// Whether there is a step to redo, none while an edit is open or pending.
  [[nodiscard]] bool CanRedo() const override;
  void Undo() override;
  void Redo() override;

 private:
  [[nodiscard]] bool EnsureSession();
  void Changed();
  void Settled(bool ok);

  toolkit::Application *application_;
  toolkit::MemoryPort *memory_;
  std::unique_ptr<SheetSession> session_;
  std::optional<Records> staged_;
  // The window goes before the session it asks.
  std::unique_ptr<SheetWindow> window_;
  std::function<void(bool)> settling_;
  // Whether no file has been read or written yet (R27).
  bool untitled_ = true;
};

}  // namespace solibre::spreadsheet

#endif  // SOLIBRE_SPREADSHEET_SHEET_DOCUMENT_H_
