// One text file as the toolkit's `Document` (text-editor R19 to R28, R56,
// toolkit-parts R60): it reads and writes UTF-8 text with the file's line
// ending (`core/document_text.h`), shows it in a window holding a text area
// that fills it, and keeps each edit as a step of the document's undo stack.
#ifndef SOLIBRE_TEXT_EDITOR_TEXT_DOCUMENT_H_
#define SOLIBRE_TEXT_EDITOR_TEXT_DOCUMENT_H_

// jscpd:ignore-start (a header names the headers it uses, as its source does)
#include <cstddef>
#include <expected>
#include <functional>
#include <optional>
#include <string>

#include <solibre/app-framework/document.h>
#include <solibre/app-framework/document_files.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/status_bar.h>
#include <solibre/toolkit/text_area.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/document_text.h"
#include "view_menu.h"

namespace solibre::texteditor {

/// One document of Text Editor.
class TextDocument final : public appframework::Document {
 public:
  /// A document of `application`, which is connected, whose undo steps are
  /// held in `memory`, whose status bar follows `view`. All three outlive
  /// it.
  TextDocument(toolkit::Application &application, memory::MemoryPort &memory,
               ViewMenu &view);

  /// Reads `bytes` as text in place (R22): `Refusal::kUnreadable` when they
  /// aren't UTF-8 text or hold a NUL. The text is staged for `Show`; on a
  /// shown document it replaces the window's text and the bar's line ending
  /// at once, `Refusal::kNoMemory` when the toolkit can't hold it
  /// (file-tracking R33), the text as it was then.
  [[nodiscard]] std::expected<void, appframework::Refusal> Read(
      appframework::FileBytes bytes) override;
  /// Makes the window, 640 by 480 units, titled `title`, its text area
  /// holding what `Read` staged, set in the window's first transaction
  /// (R20); the toolkit's error when the display or the worker refuses.
  [[nodiscard]] std::expected<std::reference_wrapper<toolkit::Window>,
                              toolkit::Error>
  Show(const std::string &title) override;
  /// The text with the file's own line ending (R23), a chunk at a time.
  [[nodiscard]] appframework::Chunks Write() override;
  /// Calls `done` with true in a later turn: the text area holds no edit
  /// open.
  void Settle(std::function<void(bool done)> done) override;

 private:
  // The window's content: the text area, holding what `Read` staged.
  [[nodiscard]] std::expected<void, toolkit::Error> Fill(
      toolkit::Window &window);
  // Fills the status bar, which follows the caret of `area`.
  [[nodiscard]] std::expected<void, toolkit::Error> FillBar(
      toolkit::StatusBar &bar, toolkit::TextArea &area);

  toolkit::Application *application_;
  ViewMenu *view_;
  // The bar's follow of the View menu, made once `Fill` has wholly
  // succeeded, so a document kept for a refused fill's alert holds none. It
  // goes with the document, which the controller drops in the turn its
  // window closes, before the window and its bar.
  std::optional<ViewMenu::Follower> follower_;
  std::optional<appframework::FileBytes> staged_;
  std::size_t staged_size_ = 0;
  Ending ending_ = Ending::kLf;
  // The window's text area, once the window is shown.
  std::optional<std::reference_wrapper<toolkit::TextArea>> area_;
  // The bar's label that names the encoding and the line ending, which the
  // window holds as long as the area.
  std::optional<std::reference_wrapper<toolkit::Label>> encoding_;
};

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_TEXT_DOCUMENT_H_
