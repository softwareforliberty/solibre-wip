// The dialogs: a short exchange with the user in a window of the app
// (spreadsheet R51, Toolkit API).
#ifndef SOLIBRE_TOOLKIT_DIALOG_H_
#define SOLIBRE_TOOLKIT_DIALOG_H_
// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
class DialogState;
struct DialogMaker;
}  // namespace detail

/// The base of `PromptDialog` and `MessageDialog`: a short exchange with the
/// user in an ordinary window of the app, 420 by 160 units, which can't be
/// resized, owned by a `Window`, or by the app when none is given. The window
/// holds its text, wrapping in `font.body`, then its buttons in a row aligned
/// at the end, the last the default, which Enter presses. Escape, the close
/// button and Super+W answer with the cancel button, and do nothing when there
/// is none. An answer closes the dialog, then calls its handler, always in a
/// later turn than `Show`. The dialog closes unanswered, calling no handler,
/// when its owner closes or by `Close`.
///
/// The application owns a dialog as it owns its window: a reference to one is
/// not used after it closes.
class SOLIBRE_TOOLKIT_EXPORT Dialog {
 public:
  Dialog(const Dialog &) = delete;
  Dialog &operator=(const Dialog &) = delete;
  Dialog(Dialog &&) = delete;
  Dialog &operator=(Dialog &&) = delete;
  virtual ~Dialog();

  /// Closes the dialog at the end of the turn, unanswered.
  void Close();
  /// Asks the display to raise the dialog's window above the others and focus
  /// it.
  void Raise();

 protected:
  /// A dialog of `application`, which outlives it.
  explicit Dialog(Application &application);
  /// What the dialog is made of and does, which the derived class's `Show`
  /// fills.
  [[nodiscard]] detail::DialogState &State() { return *state_; }

 private:
  friend struct detail::DialogMaker;
  std::shared_ptr<detail::DialogState> state_;
};

/// A dialog that asks, and waits for an answer.
class SOLIBRE_TOOLKIT_EXPORT PromptDialog final : public Dialog {
 public:
  /// Shows a dialog of `application`, owned by `owner` or, when that is null,
  /// by the application, titled `title`, saying `text`, with one to three
  /// `buttons`, each 1 to 64 bytes of display text, and `cancel` the index of
  /// the one Escape, the close button and Super+W answer with, or none.
  /// `Error::kOutOfRange` for any other, `Error::kNotConnected` before
  /// `Connect`, and the error the display's refusal of the window gives:
  /// nothing is shown then and no handler is ever called.
  [[nodiscard]] static std::expected<std::reference_wrapper<PromptDialog>,
                                     Error>
  Show(Application &application, Window *owner, std::string title,
       const std::string &text, const std::vector<std::string> &buttons,
       std::optional<std::size_t> cancel);

  /// Sets what runs, on the thread of the event loop, when the user answers,
  /// given the index of the button that answered.
  void OnAnswered(std::function<void(std::size_t index)> handler);

 private:
  friend struct detail::DialogMaker;
  explicit PromptDialog(Application &application) : Dialog(application) {}
};

/// A dialog that tells something.
class SOLIBRE_TOOLKIT_EXPORT MessageDialog final : public Dialog {
 public:
  /// Shows a dialog as `PromptDialog::Show` does, with the one `button`, 1 to
  /// 64 bytes of display text, which is also its cancel button.
  [[nodiscard]] static std::expected<std::reference_wrapper<MessageDialog>,
                                     Error>
  Show(Application &application, Window *owner, std::string title,
       const std::string &text, std::string button = "OK");

  /// Sets what runs, on the thread of the event loop, when the user dismisses
  /// the dialog.
  void OnDismissed(std::function<void()> handler);

 private:
  friend struct detail::DialogMaker;
  explicit MessageDialog(Application &application) : Dialog(application) {}
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_DIALOG_H_
