// The frame every dialog is made in: its window, the text and the buttons in
// its card, and the one place that answers or closes it. Internal.
#ifndef SOLIBRE_TOOLKIT_API_DIALOG_FRAME_H_
#define SOLIBRE_TOOLKIT_API_DIALOG_FRAME_H_

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

namespace solibre::toolkit::detail {

/// What a dialog is made of and does: its window, what answers it and its
/// buttons. The dialog object owns it, and the dialog's window owns the
/// object.
// The members are the dialog's own, shared by the frame and the dialogs.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
class DialogState {
 public:
  explicit DialogState(Application &application) : application_(&application) {}

  Application *application_;
  Window *window_ = nullptr;
  std::optional<std::size_t> cancel_;
  std::optional<std::size_t> default_;
  std::function<void(std::optional<std::size_t>)> on_answer_;
  bool done_ = false;

  /// An answer: closes the window, then, in a later turn, calls the handler.
  void Answer(std::optional<std::size_t> index) {
    if (done_) {
      return;
    }
    done_ = true;
    window_->Close();
    // The handler is copied: the dialog may be gone by the time it runs.
    application_->Post([handler = on_answer_, index] {
      if (handler) {
        handler(index);
      }
    });
  }

  /// Escape, the close button, Super+W or the owner closing: the cancel
  /// button's answer, or none.
  void Escaped() { Answer(cancel_); }

  /// Enter: the default button's answer, or nothing.
  void Entered() {
    if (default_) {
      Answer(default_);
    }
  }

  /// Closes the dialog calling no handler.
  void CloseUnanswered() {
    if (done_) {
      return;
    }
    done_ = true;
    window_->Close();
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What a dialog is opened with besides its title and text.
struct DialogShape {
  /// The buttons, from the start of the row.
  std::vector<ButtonSpec> buttons;
  /// Makes the one button both cancel and default, whatever its role.
  bool message = false;
};

/// Opens the dialogs.
struct DialogFrame {
  /// As `DialogMaker::Open`, with the dialog's `shape`.
  [[nodiscard]] static std::expected<void, Error> Open(
      Application &application, const std::shared_ptr<Dialog> &dialog,
      std::optional<std::reference_wrapper<Window>> owner,
      const std::string &title, const std::string &text,
      const DialogShape &shape);
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_DIALOG_FRAME_H_
