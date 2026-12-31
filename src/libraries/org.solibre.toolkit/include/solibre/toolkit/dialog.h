// The dialogs: a short exchange with the user in a window of the app
// (spreadsheet R51, Toolkit API).
#ifndef SOLIBRE_TOOLKIT_DIALOG_H_
#define SOLIBRE_TOOLKIT_DIALOG_H_
// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <cstddef>
#include <cstdint>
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
struct DialogFrame;
struct DialogMaker;
}  // namespace detail

/// What a dialog's button means to the dialog (toolkit-parts R38). A dialog
/// has at most one cancel button and one default button.
enum class ButtonRole : std::uint8_t {
  /// An ordinary button.
  kPlain,
  /// The button Escape, the close button and Super+W press. It carries no
  /// value: pressing it answers none.
  kCancel,
  /// The button Enter presses.
  kDefault,
  /// A button for what can't be undone, drawn in the theme's
  /// button.destructive colors.
  kDestructive,
};

/// A button of a `PromptDialog<T>`: its text (1 to 64 bytes), its role, and
/// the value the app gets when it is pressed, which a cancel button has none
/// of and every other has.
template <typename T>
struct DialogButton {
  /// The button's text.
  std::string title;
  /// What the button means to the dialog.
  ButtonRole role = ButtonRole::kPlain;
  /// The app's value for the button, none for a cancel button.
  std::optional<T> value;
};

namespace detail {

/// A button as the untyped dialog has it.
struct ButtonSpec {
  /// The button's text.
  std::string title;
  /// The button's role.
  ButtonRole role = ButtonRole::kPlain;
};

}  // namespace detail

class Dialog;

/// A way for the app to reach a dialog that may have closed: it holds the
/// dialog weakly, so after the dialog is gone `Raise`, `Close` and `IsOpen`
/// do nothing, and no reference to a dead dialog is ever used. A default
/// handle names no dialog (toolkit-parts R38).
class SOLIBRE_TOOLKIT_EXPORT DialogHandle {
 public:
  DialogHandle() = default;
  /// Raises the dialog's window as `Dialog::Raise` does. True when the dialog
  /// was open, false when it is gone or answered, which asks nothing.
  [[nodiscard]] bool Raise() const;
  /// Closes the dialog as `Dialog::Close` does, calling no handler; nothing
  /// when the dialog is gone.
  void Close() const;
  /// Whether the dialog is still open.
  [[nodiscard]] bool IsOpen() const;

 private:
  friend class Dialog;
  explicit DialogHandle(std::weak_ptr<Dialog> dialog)
      : dialog_(std::move(dialog)) {}
  std::weak_ptr<Dialog> dialog_;
};

/// The base of the dialogs: a short exchange with the user in an ordinary
/// window of the app, which can't be resized, kept above its owner, a window
/// of the app, or an ordinary window when it has none. The window shows the
/// dialog's text, wrapping in `font.body`; each dialog says its size, what
/// else it shows and how it ends.
///
/// The application owns a dialog as it owns its window: a reference to one is
/// not used after it closes.
class SOLIBRE_TOOLKIT_EXPORT Dialog
    : public std::enable_shared_from_this<Dialog> {
 public:
  Dialog(const Dialog &) = delete;
  Dialog &operator=(const Dialog &) = delete;
  Dialog(Dialog &&) = delete;
  Dialog &operator=(Dialog &&) = delete;
  virtual ~Dialog();

  /// Closes the dialog at the end of the turn, calling no handler.
  void Close();
  /// Asks the display to raise the dialog's window above the others and focus
  /// it. Does nothing once the dialog has been answered or closed.
  void Raise();
  /// A handle to the dialog that stays safe to use after the dialog is gone
  /// (toolkit-parts R38).
  [[nodiscard]] DialogHandle Handle();

 protected:
  /// A dialog of `application`, which outlives it.
  explicit Dialog(Application &application);
  /// Sets what runs, on the thread of the event loop, once the user has
  /// answered: the index of the button pressed, or none for nothing chosen.
  void SetAnswerHandler(
      std::function<void(std::optional<std::size_t>)> handler);

 private:
  friend struct detail::DialogFrame;
  friend struct detail::DialogMaker;
  friend class DialogHandle;
  std::shared_ptr<detail::DialogState> state_;
};

namespace detail {

/// Makes and shows the dialogs, which only it may open.
struct SOLIBRE_TOOLKIT_EXPORT DialogMaker {
  /// Shows `dialog`, which the dialog's window then holds, as a window of
  /// `application` owned by `owner`, or by the application when none is
  /// given, titled `title`, saying `text`, with `buttons`. `message` makes
  /// its one button both cancel and default. `Error::kOutOfRange` for more or
  /// fewer than one to three buttons, a button text of other than 1 to 64
  /// bytes, a second cancel or default button, and an owner that is not a
  /// normal window of the application whose creation an earlier turn sent;
  /// `Error::kNotConnected` before `Connect`, and the error the display's
  /// refusal of the window gives. Nothing is shown then and no handler is
  /// ever called.
  [[nodiscard]] static std::expected<void, Error> Open(
      Application &application, const std::shared_ptr<Dialog> &dialog,
      std::optional<std::reference_wrapper<Window>> owner,
      const std::string &title, const std::string &text,
      const std::vector<ButtonSpec> &buttons, bool message);
};

}  // namespace detail

/// A dialog that asks, and waits for an answer: the app's value of the button
/// pressed, or none for nothing chosen.
///
/// Its window is 420 by 160 units, and holds its text, then its buttons in a
/// row aligned at the end. Escape, the close button and Super+W press the
/// cancel button, or with none answer none; Enter presses the default button,
/// or with none does nothing. An answer closes the dialog, then calls its
/// handler, always in a later turn than `Show`. The owner closing answers
/// none; `Close` closes the dialog calling no handler.
template <typename T>
class PromptDialog final : public Dialog {
 public:
  /// Shows a dialog of `application`, owned by `owner` or, with none, by the
  /// application, titled `title`, saying `text`, with one to three `buttons`,
  /// each 1 to 64 bytes of display text. `Error::kOutOfRange` for any other,
  /// for a cancel button that has a value or another that has none, and for
  /// more than one cancel or default button; `Error::kNotConnected` before
  /// `Connect`, and the error the display's refusal of the window gives:
  /// nothing is shown then and no handler is ever called.
  [[nodiscard]] static std::expected<std::reference_wrapper<PromptDialog>,
                                     Error>
  Show(Application &application,
       std::optional<std::reference_wrapper<Window>> owner,
       const std::string &title, const std::string &text,
       std::vector<DialogButton<T>> buttons) {
    std::vector<detail::ButtonSpec> specs;
    std::vector<std::optional<T>> values;
    for (DialogButton<T> &button : buttons) {
      if ((button.role == ButtonRole::kCancel) == button.value.has_value()) {
        return std::unexpected(Error::kOutOfRange);
      }
      specs.push_back({std::move(button.title), button.role});
      values.push_back(std::move(button.value));
    }
    const std::shared_ptr<PromptDialog> dialog(
        new PromptDialog(application, std::move(values)));
    const auto opened = detail::DialogMaker::Open(application, dialog, owner,
                                                  title, text, specs, false);
    if (!opened) {
      return std::unexpected(opened.error());
    }
    return std::ref(*dialog);
  }

  /// Sets what runs, on the thread of the event loop, when the user answers,
  /// given the value of the button pressed, or none for nothing chosen.
  void OnAnswer(std::function<void(std::optional<T> answer)> handler) {
    SetAnswerHandler([values = values_, handler = std::move(handler)](
                         std::optional<std::size_t> index) {
      if (handler) {
        handler(index ? values.at(*index) : std::nullopt);
      }
    });
  }

 private:
  PromptDialog(Application &application, std::vector<std::optional<T>> values)
      : Dialog(application), values_(std::move(values)) {}

  std::vector<std::optional<T>> values_;
};

/// A dialog that tells something.
///
/// Its window is 420 by 160 units, and holds its text, then its one button at
/// the end of a row. The button, Enter, Escape, the close button, Super+W and
/// the owner closing each dismiss it: the dialog closes, then calls its
/// handler, always in a later turn than `Show`. `Close` closes the dialog
/// calling no handler.
class SOLIBRE_TOOLKIT_EXPORT MessageDialog final : public Dialog {
 public:
  /// Shows a dialog as `PromptDialog::Show` does, with the one `button`, 1 to
  /// 64 bytes of display text, which is both its cancel and its default
  /// button.
  [[nodiscard]] static std::expected<std::reference_wrapper<MessageDialog>,
                                     Error>
  Show(Application &application,
       std::optional<std::reference_wrapper<Window>> owner,
       const std::string &title, const std::string &text,
       std::string button = "OK");

  /// Sets what runs, on the thread of the event loop, when the dialog is
  /// dismissed in any way but by `Close`: the button, Enter, Escape, the close
  /// button, Super+W or the owner closing.
  void OnDismissed(std::function<void()> handler);

 private:
  explicit MessageDialog(Application &application) : Dialog(application) {}
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_DIALOG_H_
