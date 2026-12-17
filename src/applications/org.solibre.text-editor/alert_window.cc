#include "alert_window.h"

#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "core/editor_state.h"
#include "ignore.h"
#include "window_parts.h"

// The sizes and names are the spec's Alerts, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::texteditor {

namespace {

constexpr toolkit::Size kWindowSize{420, 160};
constexpr const char *kTitle = "Text Editor";
constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kKeypadEnter = 0xff8d;
constexpr std::uint32_t kEscape = 0xff1b;

// A button of an alert: what it says and what it answers.
struct ButtonSpec {
  const char *text;
  Button button;
};

// The text of `kind` for the file `name`, a display name, and the system's
// `error` where the alert says it.
std::string TextOf(AlertKind kind, const std::string &name, int error) {
  const std::string quoted = "\xE2\x80\x9C" + name + "\xE2\x80\x9D";
  switch (kind) {
    case AlertKind::kNotAFile:
      return quoted + " can't be opened because it isn't a file.";
    case AlertKind::kNoMemory:
      return quoted + " can't be opened because there isn't enough memory.";
    case AlertKind::kNotText:
      return quoted + " can't be opened because it isn't UTF-8 text.";
    case AlertKind::kOpenFailed:
      return quoted + " can't be opened: " + std::strerror(error);
    case AlertKind::kSaveFailed:
      return quoted + " couldn't be saved: " + std::strerror(error);
    case AlertKind::kReplace:
      return quoted + " already exists. Replace it?";
    case AlertKind::kSaveChanges:
      return "Save changes to " + quoted + "?";
  }
  return {};
}

// The buttons of `kind`, in order, the last the default.
std::vector<ButtonSpec> ButtonsOf(AlertKind kind) {
  switch (kind) {
    case AlertKind::kReplace:
      return {{"Cancel", Button::kCancel}, {"Replace", Button::kReplace}};
    case AlertKind::kSaveChanges:
      return {{"Don't Save", Button::kDontSave},
              {"Cancel", Button::kCancel},
              {"Save", Button::kSave}};
    case AlertKind::kNotAFile:
    case AlertKind::kNoMemory:
    case AlertKind::kNotText:
    case AlertKind::kOpenFailed:
    case AlertKind::kSaveFailed:
      break;
  }
  return {{"OK", Button::kOk}};
}

// Adds the row of buttons, aligned to the end, to `column`, each telling
// `shared`'s owner what it answers.
template <typename Shared>
void AddButtons(toolkit::Column &column, const std::vector<ButtonSpec> &buttons,
                const std::shared_ptr<Shared> &shared) {
  toolkit::Row *row = AddButtonRow(column);
  if (row == nullptr) {
    return;
  }
  for (const ButtonSpec &spec : buttons) {
    auto button = std::make_unique<toolkit::Button>(spec.text);
    button->OnClicked([shared, answer = spec.button] {
      if (shared->live && shared->handlers.on_pressed) {
        shared->handlers.on_pressed(answer);
      }
    });
    Ignore(row->Add(std::move(button)));
  }
}

// Has the window tell `shared`'s owner when it is closed, and when Return or
// Escape is pressed.
template <typename Shared>
void WatchWindow(toolkit::Window &window,
                 const std::shared_ptr<Shared> &shared) {
  window.OnClose([shared] {
    if (shared->live && shared->handlers.on_escaped) {
      shared->handlers.on_escaped();
    }
    // The owner closes the alert, if it is to close.
    return false;
  });
  window.OnKey([shared](const toolkit::Key &key) {
    if (!key.pressed || !shared->live) {
      return;
    }
    if ((key.keysym == kReturn || key.keysym == kKeypadEnter) &&
        shared->handlers.on_pressed) {
      shared->handlers.on_pressed(shared->default_button);
    } else if (key.keysym == kEscape && shared->handlers.on_escaped) {
      shared->handlers.on_escaped();
    }
  });
}

// Adds the alert's text, which grows to fill what the buttons leave.
void AddMessage(toolkit::Column &column, const std::string &text) {
  auto label = std::make_unique<toolkit::Label>(text);
  Ignore(label->SetFont("font.body"));
  Ignore(label->SetWrap(toolkit::Wrap::kWords));
  Ignore(label->SetGrow(1));
  Ignore(column.Add(std::move(label)));
}

}  // namespace

AlertWindow::AlertWindow(toolkit::Application &application, Handlers handlers)
    : application_(&application), shared_(std::make_shared<Shared>()) {
  shared_->handlers = std::move(handlers);
}

// The toolkit owns the window and destroys it when the loop ends; its handlers
// reach only `shared_`, which this stops them using.
AlertWindow::~AlertWindow() { shared_->live = false; }

bool AlertWindow::Open(AlertKind kind, const std::string &name, int error) {
  auto made = application_->CreateWindow(
      kTitle, kWindowSize, {.resizable = false, .minimum = kWindowSize});
  if (!made) {
    return false;
  }
  window_ = &made->get();
  const std::vector<ButtonSpec> buttons = ButtonsOf(kind);
  shared_->default_button = buttons.back().button;
  WatchWindow(*window_, shared_);
  toolkit::Column *column = SetCardContent(*window_);
  if (column == nullptr) {
    Close();
    return false;
  }
  AddMessage(*column, TextOf(kind, name, error));
  AddButtons(*column, buttons, shared_);
  return true;
}

void AlertWindow::Raise() {
  if (window_ != nullptr) {
    Ignore(window_->Raise());
  }
}

void AlertWindow::Close() {
  if (window_ == nullptr) {
    return;
  }
  window_->Close();
  window_ = nullptr;
  PostClosed(*application_, shared_);
}

}  // namespace solibre::texteditor
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
