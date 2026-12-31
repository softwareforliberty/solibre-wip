// The input dialog: the dialog frame with a field between the text and the
// buttons (basic-widgets R30 to R34).
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/input_dialog.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/window.h>

#include "core/looks.h"
#include "dialog_frame.h"

namespace solibre::toolkit {

namespace {

// The window's height in units.
constexpr int kInputDialogHeight = 208;

// The buttons' places in the row.
constexpr std::size_t kCancelButton = 0;
constexpr std::size_t kOkButton = 1;

// The field of `options`, named by `text`, taking their other values. What the
// field refuses, whatever its error, is an option outside its limits.
std::expected<std::unique_ptr<TextField>, Error> MakeField(
    const std::string &text, InputDialogOptions &options) {
  auto field = std::make_unique<TextField>();
  // The text may be longer than a label may be, so the name is cut.
  Ignore(field->SetLabel(detail::LabelLook(text).item.label));
  // The maximum goes before the text, which it limits.
  const bool taken =
      (!options.max_length || field->SetMaxLength(*options.max_length)) &&
      field->SetPlaceholder(std::move(options.placeholder).value_or("")) &&
      field->SetText(std::move(options.start));
  if (!taken) {
    return std::unexpected(Error::kOutOfRange);
  }
  return field;
}

}  // namespace

std::expected<std::reference_wrapper<InputDialog>, Error> InputDialog::Show(
    Application &application,
    std::optional<std::reference_wrapper<Window>> owner,
    const std::string &title, const std::string &text,
    InputDialogOptions options) {
  auto field = MakeField(text, options);
  if (!field) {
    return std::unexpected(field.error());
  }
  const std::shared_ptr<InputDialog> dialog(new InputDialog(application));
  TextField &asked = **field;
  detail::DialogShape shape;
  shape.buttons = {
      {.title = std::move(options.cancel), .role = ButtonRole::kCancel},
      {.title = std::move(options.ok), .role = ButtonRole::kDefault}};
  shape.content = *std::move(field);
  shape.height = kInputDialogHeight;
  const auto opened = detail::DialogFrame::Open(application, dialog, owner,
                                                title, text, std::move(shape));
  if (!opened) {
    return std::unexpected(opened.error());
  }
  // Only a field in a window can ask for the focus.
  asked.Focus();
  InputDialog *made = dialog.get();
  if (options.check) {
    const auto judge = [made, check = *std::move(options.check)](
                           const std::string &value) {
      detail::DialogFrame::State(*made).EnableButton(kOkButton, check(value));
    };
    judge(asked.Text());
    // The edit stands as the user made it.
    asked.OnEdited(
        [judge](const std::string &value) -> std::optional<std::string> {
          judge(value);
          return std::nullopt;
        });
  }
  // The state is the dialog's own, so the dialog and its field outlive it.
  detail::DialogFrame::State(*dialog).on_button_ = [made,
                                                    &asked](std::size_t index) {
    made->Answered(index == kCancelButton
                       ? std::nullopt
                       : std::optional<std::string>(asked.Text()));
  };
  detail::DialogFrame::State(*dialog).on_way_out_ =
      [made](detail::WayOut /*way*/) { made->Answered(std::nullopt); };
  // The field keeps its Enter from the window, so it passes it on.
  asked.OnSubmitted([made] { detail::DialogFrame::State(*made).Entered(); });
  return std::ref(*dialog);
}

void InputDialog::OnAnswer(
    std::function<void(std::optional<std::string> answer)> handler) {
  handler_ = std::move(handler);
}

void InputDialog::Answered(std::optional<std::string> answer) {
  // The handler and the text are copied: the dialog and its field are gone by
  // the time it runs.
  detail::DialogFrame::State(*this).Finish(
      [handler = handler_, answer = std::move(answer)] {
        if (handler) {
          handler(answer);
        }
      });
}

}  // namespace solibre::toolkit
