#include <solibre/toolkit/menu.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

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

// jscpd:ignore-start (a menu and a submenu hold their entries the same way)

std::expected<std::reference_wrapper<MenuItem>, Error> Menu::AddItem(
    std::string title, std::string shortcut) {
  const auto id = detail::CoreAccess::Menus(*application_)
                      .AddItem(key_, std::move(title), std::move(shortcut));
  if (!id) {
    return std::unexpected(id.error());
  }
  // The constructor is private to this class, so make_unique cannot call it.
  items_.push_back(std::unique_ptr<MenuItem>(new MenuItem(*application_, *id)));
  detail::CoreAccess::EntriesOf(*application_, *this).ids.push_back(*id);
  return std::ref(*items_.back());
}

std::expected<void, Error> Menu::AddSeparator() {
  const auto added =
      detail::CoreAccess::Menus(*application_).AddSeparator(key_);
  if (added) {
    detail::CoreAccess::EntriesOf(*application_, *this).ids.push_back(0);
  }
  return added;
}

std::expected<std::pair<std::reference_wrapper<MenuItem>,
                        std::reference_wrapper<Submenu>>,
              Error>
Menu::AddSubmenu(std::string title) {
  const auto id = detail::CoreAccess::Menus(*application_)
                      .AddSubmenu(key_, std::move(title));
  if (!id) {
    return std::unexpected(id.error());
  }
  // The constructors are private to these classes, so make_unique cannot call
  // them.
  items_.push_back(std::unique_ptr<MenuItem>(new MenuItem(*application_, *id)));
  detail::MenuEntries &kept =
      detail::CoreAccess::EntriesOf(*application_, *this);
  kept.submenus.push_back(
      std::unique_ptr<Submenu>(new Submenu(*application_, key_, *id)));
  kept.ids.push_back(*id);
  return std::pair{std::ref(*items_.back()), std::ref(*kept.submenus.back())};
}

std::expected<void, Error> Menu::RemoveAt(std::size_t index) {
  const auto removed =
      detail::CoreAccess::Menus(*application_).RemoveAt(key_, index);
  if (!removed) {
    return removed;
  }
  detail::MenuEntries &kept =
      detail::CoreAccess::EntriesOf(*application_, *this);
  const std::uint32_t id = kept.ids.at(index);
  kept.ids.erase(kept.ids.begin() + static_cast<std::ptrdiff_t>(index));
  std::erase_if(items_, [id](const auto &item) { return item->id_ == id; });
  std::erase_if(kept.submenus,
                [id](const auto &sub) { return sub->id_ == id; });
  return {};
}

std::size_t Menu::Size() const {
  return detail::CoreAccess::EntriesOf(*application_, *this).ids.size();
}

Submenu::~Submenu() = default;

std::expected<std::reference_wrapper<MenuItem>, Error> Submenu::AddItem(
    std::string title, std::string shortcut) {
  const auto id =
      detail::CoreAccess::Menus(*application_)
          .AddItem(key_, std::move(title), std::move(shortcut), id_);
  if (!id) {
    return std::unexpected(id.error());
  }
  items_.push_back(std::unique_ptr<MenuItem>(new MenuItem(*application_, *id)));
  entries_.push_back(*id);
  return std::ref(*items_.back());
}

std::expected<void, Error> Submenu::AddSeparator() {
  const auto added =
      detail::CoreAccess::Menus(*application_).AddSeparator(key_, id_);
  if (added) {
    entries_.push_back(0);
  }
  return added;
}

std::expected<void, Error> Submenu::RemoveAt(std::size_t index) {
  const auto removed =
      detail::CoreAccess::Menus(*application_).RemoveAt(key_, index, id_);
  if (!removed) {
    return removed;
  }
  const std::uint32_t id = entries_.at(index);
  entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(index));
  std::erase_if(items_, [id](const auto &item) { return item->id_ == id; });
  return {};
}

std::size_t Submenu::Size() const { return entries_.size(); }
// jscpd:ignore-end

std::expected<void, Error> Menu::SetTitle(std::string title) {
  return detail::CoreAccess::Menus(*application_)
      .SetMenuTitle(key_, std::move(title));
}

void Menu::Remove() { detail::CoreAccess::RemoveMenu(*application_, *this); }

}  // namespace solibre::toolkit
