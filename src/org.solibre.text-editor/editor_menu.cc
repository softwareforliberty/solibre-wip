#include "editor_menu.h"

#include <expected>
#include <functional>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/menu.h>

#include "core/editor_state.h"

namespace solibre::texteditor {

namespace {

constexpr const char *kFileMenu = "File";
constexpr const char *kNew = "New";
constexpr const char *kNewShortcut = "Super+N";
constexpr const char *kOpen = "Open\xE2\x80\xA6";
constexpr const char *kOpenShortcut = "Super+O";
constexpr const char *kCloseWindow = "Close Window";
constexpr const char *kSave = "Save";
constexpr const char *kSaveShortcut = "Super+S";
constexpr const char *kSaveAs = "Save As\xE2\x80\xA6";
constexpr const char *kSaveAsShortcut = "Super+Shift+S";

// Adds an item that runs `handler` when picked, and gives it, or null when the
// toolkit refuses.
toolkit::MenuItem *AddItem(toolkit::Menu &menu, const char *title,
                           const char *shortcut,
                           std::function<void()> handler) {
  auto item = menu.AddItem(title, shortcut);
  if (!item) {
    return nullptr;
  }
  item->get().OnPicked(std::move(handler));
  return &item->get();
}

// What a toolkit call that can fail gave, when the menu goes on whatever it
// says: the enabled state is the spec's own.
template <typename T>
void Ignore(const std::expected<T, toolkit::Error> & /*result*/) {}

}  // namespace

bool EditorMenu::Build() {
  auto made = application_->AddMenu(kFileMenu);
  if (!made) {
    return false;
  }
  toolkit::Menu &menu = made->get();
  const bool added =
      AddItem(menu, kNew, kNewShortcut, handlers_.on_new) != nullptr &&
      AddItem(menu, kOpen, kOpenShortcut, handlers_.on_open) != nullptr &&
      menu.AddSeparator().has_value();
  close_ = AddItem(menu, kCloseWindow, "", handlers_.on_close_window);
  save_ = AddItem(menu, kSave, kSaveShortcut, handlers_.on_save);
  save_as_ = AddItem(menu, kSaveAs, kSaveAsShortcut, handlers_.on_save_as);
  if (!added || close_ == nullptr || save_ == nullptr || save_as_ == nullptr) {
    return false;
  }
  Update(MenuState{});
  return true;
}

void EditorMenu::Update(const MenuState &state) {
  if (close_ != nullptr) {
    Ignore(close_->SetEnabled(state.close));
  }
  if (save_ != nullptr) {
    Ignore(save_->SetEnabled(state.save));
  }
  if (save_as_ != nullptr) {
    Ignore(save_as_->SetEnabled(state.save_as));
  }
}

}  // namespace solibre::texteditor
