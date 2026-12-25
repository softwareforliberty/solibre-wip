#include <solibre/toolkit/menu.h>

#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>

#include "core/menu_model.h"
#include "core_access.h"

namespace solibre::toolkit {

std::expected<void, Error> MenuItem::SetTitle(std::string title) {
  return detail::CoreAccess::Menus(*application_)
      .SetItemTitle(id_, std::move(title));
}

std::expected<void, Error> MenuItem::SetEnabled(bool enabled) {
  return detail::CoreAccess::Menus(*application_).SetItemEnabled(id_, enabled);
}

std::expected<void, Error> MenuItem::SetShortcut(std::string shortcut) {
  return detail::CoreAccess::Menus(*application_)
      .SetItemShortcut(id_, std::move(shortcut));
}

std::expected<void, Error> MenuItem::SetChecked(bool checked) {
  return detail::CoreAccess::Menus(*application_).SetItemChecked(id_, checked);
}

bool MenuItem::IsChecked() const {
  return detail::CoreAccess::Menus(*application_).IsItemChecked(id_);
}

void MenuItem::OnPicked(std::function<void()> handler) {
  detail::CoreAccess::Menus(*application_).SetHandler(id_, std::move(handler));
}

Menu::~Menu() = default;

std::expected<std::reference_wrapper<MenuItem>, Error> Menu::AddItem(
    std::string title, std::string shortcut) {
  const auto id = detail::CoreAccess::Menus(*application_)
                      .AddItem(key_, std::move(title), std::move(shortcut));
  if (!id) {
    return std::unexpected(id.error());
  }
  // The constructor is private to this class, so make_unique cannot call it.
  items_.push_back(std::unique_ptr<MenuItem>(new MenuItem(*application_, *id)));
  return std::ref(*items_.back());
}

std::expected<void, Error> Menu::AddSeparator() {
  return detail::CoreAccess::Menus(*application_).AddSeparator(key_);
}

std::expected<void, Error> Menu::SetTitle(std::string title) {
  return detail::CoreAccess::Menus(*application_)
      .SetMenuTitle(key_, std::move(title));
}

void Menu::Remove() { detail::CoreAccess::RemoveMenu(*application_, *this); }

}  // namespace solibre::toolkit
