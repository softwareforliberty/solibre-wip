#include "files_main.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/menu.h>

#include "browse/core/files_ports.h"
#include "core/files_app.h"
#include "files_window.h"

namespace solibre::files {

namespace {

constexpr const char *kFileMenu = "File";
constexpr const char *kNewWindow = "New Window";
constexpr const char *kNewWindowShortcut = "Super+N";
constexpr const char *kCloseWindow = "Close Window";

}  // namespace

FilesMain::FilesMain(toolkit::Application &application, FolderSource &source,
                     Clock &clock, std::string home)
    : application_(&application),
      source_(&source),
      clock_(&clock),
      home_(std::move(home)) {}

bool FilesMain::Start() {
  if (auto menu = application_->AddMenu(kFileMenu)) {
    if (auto item = menu->get().AddItem(kNewWindow, kNewWindowShortcut)) {
      item->get().OnPicked([this] { static_cast<void>(NewWindow()); });
    }
    if (auto item = menu->get().AddItem(kCloseWindow)) {
      close_item_ = &item->get();
      close_item_->OnPicked([this] { CloseTarget(); });
    }
  }
  // Files has no Settings, so it sets no handler for them. On `reopen` it
  // opens a window, whether it has some or none.
  application_->OnReopen([this] { static_cast<void>(NewWindow()); });
  const bool opened = NewWindow();
  UpdateMenu();
  return opened;
}

bool FilesMain::NewWindow() {
  const WindowId window = app_.Open();
  auto made = std::make_unique<FilesWindow>(
      *application_, *source_, *clock_, home_,
      [this, window](FilesWindow &) { Forget(window); },
      [this, window](FilesWindow &) { app_.Focused(window); });
  if (!made->Open()) {
    // The display refused the window: nothing opens, and the rest carry on.
    app_.Closed(window);
    return false;
  }
  windows_[window] = std::move(made);
  UpdateMenu();
  return true;
}

// Closes the window that last had the keyboard focus. Its owner hears of the
// close in the next turn, which is when the menu changes.
void FilesMain::CloseTarget() {
  const std::optional<WindowId> target = app_.CloseTarget();
  if (!target) {
    return;
  }
  const auto found = windows_.find(*target);
  if (found != windows_.end()) {
    found->second->Close();
  }
}

void FilesMain::Forget(WindowId window) {
  app_.Closed(window);
  windows_.erase(window);
  UpdateMenu();
}

void FilesMain::UpdateMenu() {
  if (close_item_ != nullptr) {
    const auto set = close_item_->SetEnabled(app_.CanClose());
    static_cast<void>(set);
  }
}

}  // namespace solibre::files
