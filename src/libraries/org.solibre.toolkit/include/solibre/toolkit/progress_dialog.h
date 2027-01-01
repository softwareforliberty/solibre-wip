// A dialog that shows how far some work has got (basic-widgets R35 to R39).
#ifndef SOLIBRE_TOOLKIT_PROGRESS_DIALOG_H_
#define SOLIBRE_TOOLKIT_PROGRESS_DIALOG_H_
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
#include <solibre/toolkit/progress_bar.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

namespace solibre::toolkit {

/// What a `ProgressDialog` is shown with besides its title and text.
struct ProgressDialogOptions {
  /// The cancel button's text, 1 to 64 bytes, or none for no button.
  std::optional<std::string> cancel_title = std::nullopt;
  /// The bar's starting value, from 0 to 1, or none for a running bar.
  std::optional<double> value = std::nullopt;
  /// The decimal places, 0 to 3, of a percentage after the bar, or none for
  /// no percentage.
  std::optional<int> percentage_places = std::nullopt;
  /// Whether the user may close the dialog: without it, it has no close
  /// button.
  bool closeable = false;
};

/// A dialog that shows how far some work has got.
///
/// Its window holds its text, then a progress bar, then the cancel button at
/// the end of a row. It is 420 by 178 units, 130 without a button, and 14 more
/// of each with a percentage. It shows at once, and the app closes it.
class SOLIBRE_TOOLKIT_EXPORT ProgressDialog final : public Dialog {
 public:
  /// Shows a dialog as `PromptDialog::Show` does, with `options`.
  /// `Error::kOutOfRange` for an option outside its limits, and the errors of
  /// `PromptDialog::Show`; nothing is shown then and no handler is ever called.
  [[nodiscard]] static std::expected<std::reference_wrapper<ProgressDialog>,
                                     Error>
  Show(Application &application,
       std::optional<std::reference_wrapper<Window>> owner,
       const std::string &title, const std::string &text,
       const ProgressDialogOptions &options = {});

  /// Sets the dialog's text, which the dialog keeps its size for. A text that
  /// showing the dialog would refuse is refused, and the old one stays.
  [[nodiscard]] std::expected<void, Error> SetText(const std::string &text);
  /// Sets the bar's value as `ProgressBar::SetValue` does. Reaching 1 leaves
  /// the dialog open.
  [[nodiscard]] std::expected<void, Error> SetValue(
      std::optional<double> value);

 private:
  explicit ProgressDialog(Application &application) : Dialog(application) {}

  /// The dialog's bar, which its window holds.
  ProgressBar *bar_ = nullptr;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_PROGRESS_DIALOG_H_
