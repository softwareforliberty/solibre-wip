// The frame every dialog is made in: its window, the text and the buttons in
// its card, and the one place that answers or closes it. Internal.
#ifndef SOLIBRE_TOOLKIT_API_DIALOG_FRAME_H_
#define SOLIBRE_TOOLKIT_API_DIALOG_FRAME_H_

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/looks.h"

namespace solibre::toolkit::detail {

/// How the user leaves a dialog without pressing a button.
enum class WayOut : std::uint8_t {
  /// The Escape key.
  kEscape,
  /// The title bar's close button, or Super+W, which the display sends alike.
  kCloseButton,
  /// The dialog's owner closed.
  kOwnerClosed,
};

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
  /// Hears a button's press by its place in the row, in place of the answer
  /// it would give; unset, a press answers.
  std::function<void(std::size_t)> on_button_ = nullptr;
  /// Hears a way out, in place of the cancel button's answer; unset, a way
  /// out answers.
  std::function<void(WayOut)> on_way_out_ = nullptr;
  bool done_ = false;

  /// Closes the window, then, in a later turn, runs `then`; a dialog already
  /// closed does neither.
  void Finish(std::function<void()> then) {
    if (done_) {
      return;
    }
    done_ = true;
    window_->Close();
    application_->Post(std::move(then));
  }

  /// Sets the dialog's text: the label's refusal, and then the old text stays.
  [[nodiscard]] std::expected<void, Error> SetText(std::string text) {
    return text_->SetText(std::move(text));
  }

  /// Enables or disables the button at `index` from the start of the row. A
  /// disabled one answers no press from here on, whether or not a full turn
  /// let it be drawn disabled.
  void EnableButton(std::size_t index, bool enabled) {
    buttons_.at(index).takes_presses = enabled;
    Ignore(buttons_.at(index).button.get().SetEnabled(enabled));
  }

  /// Keeps the card's label of the text, which `SetText` sets.
  void Keep(Label &text) { text_ = &text; }
  /// Keeps the next button of the row, which `EnableButton` sets.
  void Keep(Button &button) { buttons_.push_back({.button = button}); }

  /// An answer: closes the window, then, in a later turn, calls the handler.
  void Answer(std::optional<std::size_t> index) {
    // The handler is copied: the dialog may be gone by the time it runs.
    Finish([handler = on_answer_, index] {
      if (handler) {
        handler(index);
      }
    });
  }

  /// Escape, the close button, Super+W or the owner closing: its hook's, or
  /// the cancel button's answer, or none.
  void LeftBy(WayOut way) {
    if (done_) {
      return;
    }
    if (on_way_out_) {
      on_way_out_(way);
    } else {
      Answer(cancel_);
    }
  }

  /// A press of the button at `index`, while it is enabled: its hook's, or
  /// its answer. A click the worker sent before the button was disabled still
  /// arrives.
  void Pressed(std::size_t index) {
    if (done_ || !buttons_.at(index).takes_presses) {
      return;
    }
    if (on_button_) {
      on_button_(index);
    } else {
      Answer(index);
    }
  }

  /// Enter: a press of the default button, if there is one.
  void Entered() {
    if (default_) {
      Pressed(*default_);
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

 private:
  /// A button of the row, and whether a press of it counts.
  struct RowButton {
    std::reference_wrapper<Button> button;
    bool takes_presses = true;
  };

  Label *text_ = nullptr;
  std::vector<RowButton> buttons_;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What a dialog is opened with besides its title and text.
struct DialogShape {
  /// The buttons, from the start of the row.
  // NOLINTNEXTLINE(readability-redundant-member-init): the compiler asks for it
  std::vector<ButtonSpec> buttons = {};
  /// Makes the one button both cancel and default, whatever its role.
  bool message = false;
  /// Allows no button at all, which then puts no row in the card.
  bool may_be_buttonless = false;
  /// What goes between the text and the buttons, or nothing.
  std::unique_ptr<Widget> content = nullptr;
  /// Whether the title bar has a close button; without one the display
  /// offers none, and Super+W does nothing.
  bool close_button = true;
  /// The window's height in units.
  int height = kDialogHeight;
};

/// Opens the dialogs.
struct DialogFrame {
  /// As `DialogMaker::Open`, with the dialog's `shape`.
  [[nodiscard]] static std::expected<void, Error> Open(
      Application &application, const std::shared_ptr<Dialog> &dialog,
      std::optional<std::reference_wrapper<Window>> owner,
      const std::string &title, const std::string &text, DialogShape shape);

  /// The state of `dialog`, for the dialogs that change it while it is open.
  [[nodiscard]] static DialogState &State(Dialog &dialog) {
    return *dialog.state_;
  }
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_DIALOG_FRAME_H_
