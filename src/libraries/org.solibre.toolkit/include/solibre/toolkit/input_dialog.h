// A dialog that asks for one line of text (basic-widgets R30 to R34).
#ifndef SOLIBRE_TOOLKIT_INPUT_DIALOG_H_
#define SOLIBRE_TOOLKIT_INPUT_DIALOG_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <expected>
#include <functional>
#include <optional>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

namespace solibre::toolkit {

/// What an `InputDialog` is shown with besides its title and text.
struct InputDialogOptions {
  /// The field's starting text, within `TextField`'s limits and no longer
  /// than the maximum length.
  // NOLINTNEXTLINE(readability-redundant-member-init): the compiler asks for it
  std::string start = {};
  /// The text drawn while the field is empty, at most 256 bytes.
  std::optional<std::string> placeholder = std::nullopt;
  /// The most code points the field holds, 1 to 1,024, or `TextField`'s own.
  std::optional<int> max_length = std::nullopt;
  /// Says whether a text is acceptable, or none for every text. It runs for
  /// the starting text and after each edit, and while it says no, the default
  /// button is disabled and Enter answers nothing.
  std::optional<std::function<bool(const std::string &text)>> check =
      std::nullopt;
  /// The default button's text, 1 to 64 bytes.
  std::string ok = "OK";
  /// The cancel button's text, 1 to 64 bytes.
  std::string cancel = "Cancel";
};

/// A dialog that asks for one line of text.
///
/// Its window is 420 by 208 units, and holds its text, then a field, then a
/// cancel and a default button in a row aligned at the end. The field is named
/// by the text and takes the focus. The default button, or Enter, answers with
/// the field's text; the cancel button, Escape, the close button, Super+W and
/// the owner closing answer none. An answer closes the dialog, then calls its
/// handler, always in a later turn than `Show`; `Close` closes the dialog
/// calling no handler.
class SOLIBRE_TOOLKIT_EXPORT InputDialog final : public Dialog {
 public:
  /// Shows a dialog as `PromptDialog::Show` does, with `options`.
  /// `Error::kOutOfRange` for an option outside its limits, and the errors of
  /// `PromptDialog::Show`; nothing is shown then and no handler is ever called.
  [[nodiscard]] static std::expected<std::reference_wrapper<InputDialog>, Error>
  Show(Application &application,
       std::optional<std::reference_wrapper<Window>> owner,
       const std::string &title, const std::string &text,
       InputDialogOptions options = {});

  /// Sets what runs, on the thread of the event loop, when the user answers,
  /// given the field's text, or none for nothing chosen.
  void OnAnswer(std::function<void(std::optional<std::string> answer)> handler);

 private:
  explicit InputDialog(Application &application) : Dialog(application) {}
  /// Closes the dialog, then, in a later turn, gives `answer` to the handler.
  void Answered(std::optional<std::string> answer);

  std::function<void(std::optional<std::string>)> handler_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_INPUT_DIALOG_H_
