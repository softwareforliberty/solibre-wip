// Files' undo step on the app's undo stack (files-app R12, R13; toolkit-parts
// R55): the one step of the last operation of all Files' windows, the stack's
// limit 1, no redo. The operations keep it through `UndoPort`; Files' Undo item
// runs and titles it.
#ifndef SOLIBRE_FILES_APP_UNDO_H_
#define SOLIBRE_FILES_APP_UNDO_H_

#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include <solibre/file-operations/operations.h>
#include <solibre/toolkit/application.h>
#include <solibre/undo/undo_stack.h>

namespace solibre::files {

class AppUndo final : public fileoperations::UndoPort {
 public:
  /// Keeps one step on the application's own undo stack, for all of Files'
  /// windows; `application` is connected and outlives this.
  explicit AppUndo(toolkit::Application &application);
  /// Takes back what it put on the application's stack: its change handler and
  /// its step, which would run into this.
  ~AppUndo() override;
  AppUndo(const AppUndo &) = delete;
  AppUndo &operator=(const AppUndo &) = delete;
  AppUndo(AppUndo &&) = delete;
  AppUndo &operator=(AppUndo &&) = delete;

  void Keep(std::string_view name,
            std::function<fileoperations::Outcome()> reverse) override;
  void Drop() override;

  /// Runs `handler` when the step, or whether there is one, may have changed.
  void OnChanged(std::function<void()> handler);
  /// Whether there is a step to undo.
  [[nodiscard]] bool CanUndo() const;
  /// The undo item's title: `Undo` and the operation's name, or `Undo` with
  /// no step (R12).
  [[nodiscard]] std::string Title() const;
  /// Reverses the last operation while the file system is as it left it, and
  /// gives what it did, or what refused it; the step is gone either way
  /// (R13). None with no step.
  [[nodiscard]] std::optional<fileoperations::Outcome> Undo();

 private:
  undo::UndoStack &stack_;
  // What the step that is running gave.
  std::optional<fileoperations::Outcome> outcome_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_APP_UNDO_H_
