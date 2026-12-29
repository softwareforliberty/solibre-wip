#include "menu_model.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>

#include "item_batches.h"
#include "ports.h"
#include "protocol/app.h"
#include "scene/menus.h"
#include "window_model.h"

namespace solibre::toolkit::detail {

namespace {

namespace app = display::protocol::app;
namespace scene = display::scene;

}  // namespace

std::optional<std::size_t> MenuModel::IndexOf(std::uint32_t key) const {
  const auto found = std::ranges::find(menus_, key, &Menu::key);
  if (found == menus_.end()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(found - menus_.begin());
}

std::optional<MenuModel::Place> MenuModel::Find(std::uint32_t id) const {
  if (id == 0) {
    return std::nullopt;
  }
  for (std::size_t menu = 0; menu < menus_.size(); ++menu) {
    const auto &items = menus_.at(menu).items;
    const auto found = std::ranges::find(items, id, &Item::id);
    if (found != items.end()) {
      return Place{menu, static_cast<std::size_t>(found - items.begin())};
    }
  }
  return std::nullopt;
}

std::expected<void, Error> MenuModel::Check(std::size_t index,
                                            const Menu &candidate) const {
  scene::AppMenus whole;
  const auto spec_of = [](const Menu &menu) {
    scene::MenuSpec spec{menu.title, {}};
    for (const Item &item : menu.items) {
      spec.items.push_back({item.id, item.title, item.enabled, item.shortcut,
                            item.checked.has_value(),
                            item.checked.value_or(false)});
    }
    return spec;
  };
  for (std::size_t each = 0; each < menus_.size(); ++each) {
    static_cast<void>(
        whole.Set(each, spec_of(each == index ? candidate : menus_.at(each))));
  }
  if (index == menus_.size()) {
    static_cast<void>(whole.Set(index, spec_of(candidate)));
  }
  return Mapped(scene::CheckMenus(whole));
}

std::expected<void, Error> MenuModel::Replace(std::size_t index, Menu next) {
  if (const auto checked = Check(index, next); !checked) {
    return checked;
  }
  dirty_.insert(next.key);
  menus_.at(index) = std::move(next);
  return {};
}

std::expected<std::uint32_t, Error> MenuModel::AddMenu(std::string title) {
  Menu menu{next_key_, std::move(title), {}};
  if (const auto checked = Check(menus_.size(), menu); !checked) {
    return std::unexpected(checked.error());
  }
  ++next_key_;
  dirty_.insert(menu.key);
  const std::uint32_t key = menu.key;
  menus_.push_back(std::move(menu));
  return key;
}

std::expected<void, Error> MenuModel::SetMenuTitle(std::uint32_t key,
                                                   std::string title) {
  const auto index = IndexOf(key);
  if (!index) {
    return std::unexpected(Error::kMenuTitleInvalid);
  }
  Menu next = menus_.at(*index);
  next.title = std::move(title);
  return Replace(*index, std::move(next));
}

void MenuModel::RemoveMenu(std::uint32_t key) {
  const auto index = IndexOf(key);
  if (!index) {
    return;
  }
  dirty_.erase(key);
  menus_.erase(menus_.begin() + static_cast<std::ptrdiff_t>(*index));
  // The menus after it move up a place, so each is sent again there.
  for (std::size_t each = *index; each < menus_.size(); ++each) {
    dirty_.insert(menus_.at(each).key);
  }
  removed_from_ = removed_from_ ? std::min(*removed_from_, *index) : *index;
}

std::expected<std::uint32_t, Error> MenuModel::AddItem(std::uint32_t key,
                                                       std::string title,
                                                       std::string shortcut) {
  const auto index = IndexOf(key);
  if (!index) {
    return std::unexpected(Error::kMenuItemInvalid);
  }
  Menu next = menus_.at(*index);
  const std::uint32_t id = next_item_;
  next.items.push_back(
      {id, std::move(title), true, std::move(shortcut), nullptr, std::nullopt});
  if (const auto replaced = Replace(*index, std::move(next)); !replaced) {
    return std::unexpected(replaced.error());
  }
  ++next_item_;
  return id;
}

std::expected<void, Error> MenuModel::AddSeparator(std::uint32_t key) {
  const auto index = IndexOf(key);
  if (!index) {
    return std::unexpected(Error::kMenuItemInvalid);
  }
  Menu next = menus_.at(*index);
  next.items.push_back({0, {}, true, {}, nullptr, std::nullopt});
  return Replace(*index, std::move(next));
}

template <typename Change>
std::expected<void, Error> MenuModel::EditItem(std::uint32_t id,
                                               const Change &change) {
  const auto place = Find(id);
  if (!place) {
    return std::unexpected(Error::kMenuItemInvalid);
  }
  Menu next = menus_.at(place->menu);
  change(next.items.at(place->item));
  return Replace(place->menu, std::move(next));
}

std::expected<void, Error> MenuModel::SetItemTitle(std::uint32_t id,
                                                   std::string title) {
  return EditItem(id, [&title](Item &item) { item.title = std::move(title); });
}

std::expected<void, Error> MenuModel::SetItemEnabled(std::uint32_t id,
                                                     bool enabled) {
  return EditItem(id, [enabled](Item &item) { item.enabled = enabled; });
}

std::expected<void, Error> MenuModel::SetItemShortcut(std::uint32_t id,
                                                      std::string shortcut) {
  return EditItem(
      id, [&shortcut](Item &item) { item.shortcut = std::move(shortcut); });
}

std::expected<void, Error> MenuModel::SetItemChecked(std::uint32_t id,
                                                     bool checked) {
  return EditItem(id, [checked](Item &item) { item.checked = checked; });
}

bool MenuModel::IsItemChecked(std::uint32_t id) const {
  const auto place = Find(id);
  return place && menus_.at(place->menu).items.at(place->item).checked == true;
}

void MenuModel::SetHandler(std::uint32_t id, std::function<void()> handler) {
  if (const auto place = Find(id)) {
    menus_.at(place->menu).items.at(place->item).handler = std::move(handler);
  }
}

void MenuModel::SetSettings(bool handles) {
  if (settings_ != handles) {
    settings_ = handles;
    settings_dirty_ = true;
  }
}

void MenuModel::Picked(std::uint32_t id) {
  const auto place = Find(id);
  if (!place) {
    return;
  }
  // A copy, as the handler may set another in its place.
  const std::function<void()> handler =
      menus_.at(place->menu).items.at(place->item).handler;
  if (handler) {
    handler();
  }
}

void MenuModel::AppendSetOf(std::size_t index,
                            std::vector<Outbound> &out) const {
  const Menu &menu = menus_.at(index);
  std::vector<app::MenuItem> items;
  items.reserve(menu.items.size());
  for (const Item &item : menu.items) {
    items.push_back({item.id, item.title, item.enabled, item.shortcut,
                     item.checked.has_value(), item.checked.value_or(false)});
  }
  const auto target = static_cast<std::uint32_t>(index);
  out.push_back(
      {Message{app::SetMenu{
           target, menu.title, {}, static_cast<std::uint32_t>(items.size())}},
       nullptr});
  AppendItemBatches(ListOf::kMenu, target, items, out);
}

std::vector<Outbound> MenuModel::Flush() {
  std::vector<Outbound> out;
  if (removed_from_ && *removed_from_ < told_) {
    out.push_back(
        {Message{app::RemoveMenu{static_cast<std::uint32_t>(*removed_from_)}},
         nullptr});
  }
  removed_from_.reset();
  for (std::size_t each = 0; each < menus_.size(); ++each) {
    if (dirty_.contains(menus_.at(each).key)) {
      AppendSetOf(each, out);
    }
  }
  dirty_.clear();
  told_ = menus_.size();
  if (settings_dirty_) {
    out.push_back({Message{app::SetApp{settings_}}, nullptr});
    settings_dirty_ = false;
  }
  return out;
}

std::vector<Outbound> MenuModel::Replay() {
  std::vector<Outbound> out;
  for (std::size_t each = 0; each < menus_.size(); ++each) {
    AppendSetOf(each, out);
  }
  if (settings_) {
    out.push_back({Message{app::SetApp{true}}, nullptr});
  }
  dirty_.clear();
  removed_from_.reset();
  told_ = menus_.size();
  settings_dirty_ = false;
  return out;
}

}  // namespace solibre::toolkit::detail
