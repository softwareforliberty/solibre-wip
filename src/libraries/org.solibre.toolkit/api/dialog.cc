#include <solibre/toolkit/dialog.h>

// jscpd:ignore-start (each file names the headers it uses)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
// jscpd:ignore-end

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/window.h>

#include "dialog_frame.h"

namespace solibre::toolkit {

namespace detail {

std::expected<void, Error> DialogMaker::Open(
    Application &application, const std::shared_ptr<Dialog> &dialog,
    std::optional<std::reference_wrapper<Window>> owner,
    const std::string &title, const std::string &text,
    const std::vector<ButtonSpec> &buttons, bool message) {
  return DialogFrame::Open(application, dialog, owner, title, text,
                           {.buttons = buttons, .message = message});
}

}  // namespace detail

Dialog::Dialog(Application &application)
    : state_(std::make_shared<detail::DialogState>(application)) {}

Dialog::~Dialog() = default;

void Dialog::Close() { state_->CloseUnanswered(); }

void Dialog::Raise() {
  if (!state_->done_) {
    Ignore(state_->window_->Raise());
  }
}

DialogHandle Dialog::Handle() { return DialogHandle(weak_from_this()); }

bool DialogHandle::Raise() const {
  const auto dialog = dialog_.lock();
  if (!dialog || dialog->state_->done_) {
    return false;
  }
  dialog->Raise();
  return true;
}

void DialogHandle::Close() const {
  if (const auto dialog = dialog_.lock()) {
    dialog->Close();
  }
}

bool DialogHandle::IsOpen() const {
  const auto dialog = dialog_.lock();
  return dialog && !dialog->state_->done_;
}

void Dialog::SetAnswerHandler(
    std::function<void(std::optional<std::size_t>)> handler) {
  state_->on_answer_ = std::move(handler);
}

std::expected<std::reference_wrapper<MessageDialog>, Error> MessageDialog::Show(
    Application &application,
    std::optional<std::reference_wrapper<Window>> owner,
    const std::string &title, const std::string &text, std::string button) {
  const std::shared_ptr<MessageDialog> dialog(new MessageDialog(application));
  const auto opened = detail::DialogMaker::Open(
      application, dialog, owner, title, text,
      {{.title = std::move(button), .role = ButtonRole::kCancel}}, true);
  if (!opened) {
    return std::unexpected(opened.error());
  }
  return std::ref(*dialog);
}

void MessageDialog::OnDismissed(std::function<void()> handler) {
  SetAnswerHandler(
      [handler = std::move(handler)](std::optional<std::size_t> /*index*/) {
        if (handler) {
          handler();
        }
      });
}

}  // namespace solibre::toolkit
