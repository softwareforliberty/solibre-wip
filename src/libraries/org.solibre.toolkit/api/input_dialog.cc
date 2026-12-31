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

// The cancel button's place in the row, which the default one follows.
constexpr std::size_t kCancelButton = 0;

}  // namespace

std::expected<std::reference_wrapper<InputDialog>, Error> InputDialog::Show(
    Application &application,
    std::optional<std::reference_wrapper<Window>> owner,
    const std::string &title, const std::string &text,
    InputDialogOptions options) {
  const std::shared_ptr<InputDialog> dialog(new InputDialog(application));
  auto field = std::make_unique<TextField>();
  // The text may be longer than a label may be, so the name is cut.
  Ignore(field->SetLabel(detail::LabelLook(text).item.label));
  TextField &asked = *field;
  detail::DialogShape shape;
  shape.buttons = {
      {.title = std::move(options.cancel), .role = ButtonRole::kCancel},
      {.title = std::move(options.ok), .role = ButtonRole::kDefault}};
  shape.content = std::move(field);
  shape.height = kInputDialogHeight;
  const auto opened = detail::DialogFrame::Open(application, dialog, owner,
                                                title, text, std::move(shape));
  if (!opened) {
    return std::unexpected(opened.error());
  }
  // Only a field in a window can ask for the focus.
  asked.Focus();
  InputDialog *made = dialog.get();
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
