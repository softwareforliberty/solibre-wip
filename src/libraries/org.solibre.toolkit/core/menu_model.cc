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

std::vector<app::MenuItem> MenuModel::WireItems(
    const std::vector<Item> &items) {
  std::vector<app::MenuItem> wire;
  wire.reserve(items.size());
  for (const Item &item : items) {
    wire.push_back({item.id, item.title, item.enabled, item.shortcut,
                    item.checked.has_value(), item.checked.value_or(false),
                    item.submenu});
  }
  return wire;
}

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
    for (std::size_t each = 0; each < items.size(); ++each) {
      const auto &inner = items.at(each).items;
      const auto in = std::ranges::find(inner, id, &Item::id);
      if (in != inner.end()) {
        return Place{menu, static_cast<std::size_t>(in - inner.begin()), each};
      }
    }
  }
  return std::nullopt;
}

const MenuModel::Item &MenuModel::At(const Place &place) const {
  const Item &top =
      menus_.at(place.menu).items.at(place.in_submenu.value_or(place.item));
  return place.in_submenu ? top.items.at(place.item) : top;
}

MenuModel::Item &MenuModel::At(Menu &menu, const Place &place) {
  Item &top = menu.items.at(place.in_submenu.value_or(place.item));
  return place.in_submenu ? top.items.at(place.item) : top;
}

template <typename Change>
std::expected<void, Error> MenuModel::EditList(std::uint32_t key,
                                               std::uint32_t submenu,
                                               const Change &change) {
  const auto index = IndexOf(key);
  if (!index) {
    return std::unexpected(Error::kMenuItemInvalid);
  }
  // The copy below needs as much room as the menu holds now.
  if (!Holds(menus_.at(*index))) {
    return std::unexpected(Error::kNoMemory);
  }
  Menu next = menus_.at(*index);
  if (submenu == 0) {
    if (const auto changed = change(next.items); !changed) {
      return changed;
    }
    return Replace(*index, std::move(next));
  }
  const auto holder = std::ranges::find(next.items, submenu, &Item::id);
  if (holder == next.items.end() || !holder->submenu) {
    return std::unexpected(Error::kMenuItemInvalid);
  }
  if (const auto changed = change(holder->items); !changed) {
    return changed;
  }
  return Replace(*index, std::move(next));
}

std::expected<void, Error> MenuModel::Check(std::size_t index,
                                            const Menu &candidate) const {
  scene::AppMenus whole;
  const auto item_spec = [](const Item &item) {
    return scene::MenuItemSpec{item.id,
                               item.title,
                               item.enabled,
                               item.shortcut,
                               item.checked.has_value(),
                               item.checked.value_or(false),
                               item.submenu};
  };
  const auto spec_of = [&item_spec](const Menu &menu) {
    scene::MenuSpec spec{menu.title, {}};
    for (const Item &item : menu.items) {
      auto &made = spec.items.emplace_back(item_spec(item));
      for (const Item &inner : item.items) {
        made.submenu.push_back(item_spec(inner));
      }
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

bool MenuModel::Holds(const Menu &menu) const {
  // The entries, submenu entries included, and the title.
  std::size_t bytes = menu.title.size() + sizeof(Menu);
  for (const Item &item : menu.items) {
    bytes += (1 + item.items.size()) * sizeof(Item);
  }
  // The port is asked for the whole room at once, then gets it back: a copy of
  // the menu is made only once it says it has it.
  const auto room = memory_->Allocate(bytes);
  if (room) {
    memory_->Free(*room, bytes);
  }
  return room.has_value();
}

std::expected<void, Error> MenuModel::Replace(std::size_t index, Menu next) {
  if (const auto checked = Check(index, next); !checked) {
    return checked;
  }
  if (!Holds(next)) {
    return std::unexpected(Error::kNoMemory);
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
                                                       std::string shortcut,
                                                       std::uint32_t submenu) {
  return AddEntry(
      key, submenu,
      {0, std::move(title), true, std::move(shortcut), nullptr, std::nullopt});
}

std::expected<std::uint32_t, Error> MenuModel::AddEntry(std::uint32_t key,
                                                        std::uint32_t submenu,
                                                        Item entry) {
  entry.id = next_item_;
  const auto id = entry.id;
  const auto added = EditList(key, submenu, [&](std::vector<Item> &items) {
    items.push_back(std::move(entry));
    return std::expected<void, Error>();
  });
  if (!added) {
    return std::unexpected(added.error());
  }
  ++next_item_;
  return id;
}

std::expected<void, Error> MenuModel::AddSeparator(std::uint32_t key,
                                                   std::uint32_t submenu) {
  return EditList(key, submenu, [](std::vector<Item> &items) {
    items.push_back({0, {}, true, {}, nullptr, std::nullopt});
    return std::expected<void, Error>();
  });
}

std::expected<std::uint32_t, Error> MenuModel::AddSubmenu(std::uint32_t key,
                                                          std::string title) {
  return AddEntry(key, 0,
                  {0, std::move(title), true, {}, nullptr, std::nullopt, true});
}

std::expected<void, Error> MenuModel::RemoveAt(std::uint32_t key,
                                               std::size_t index,
                                               std::uint32_t submenu) {
  return EditList(
      key, submenu,
      [index](std::vector<Item> &items) -> std::expected<void, Error> {
        if (index >= items.size()) {
          return std::unexpected(Error::kOutOfRange);
        }
        items.erase(items.begin() + static_cast<std::ptrdiff_t>(index));
        return {};
      });
}

template <typename Change>
std::expected<void, Error> MenuModel::EditItem(std::uint32_t id,
                                               const Change &change) {
  const auto place = Find(id);
  if (!place) {
    return std::unexpected(Error::kMenuItemInvalid);
  }
  Menu next = menus_.at(place->menu);
  change(At(next, *place));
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
  // A submenu item opens its submenu: no key picks it.
  if (const auto place = Find(id);
      place && At(*place).submenu && !shortcut.empty()) {
    return std::unexpected(Error::kOutOfRange);
  }
  return EditItem(
      id, [&shortcut](Item &item) { item.shortcut = std::move(shortcut); });
}

std::expected<void, Error> MenuModel::SetItemChecked(std::uint32_t id,
                                                     bool checked) {
  return EditItem(id, [checked](Item &item) { item.checked = checked; });
}

bool MenuModel::IsItemChecked(std::uint32_t id) const {
  const auto place = Find(id);
  return place && At(*place).checked == true;
}

void MenuModel::SetHandler(std::uint32_t id, std::function<void()> handler) {
  if (const auto place = Find(id)) {
    At(menus_.at(place->menu), *place).handler = std::move(handler);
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
  const std::function<void()> handler = At(*place).handler;
  if (handler) {
    handler();
  }
}

void MenuModel::AppendSetOf(std::size_t index,
                            std::vector<Outbound> &out) const {
  const Menu &menu = menus_.at(index);
  const auto items = WireItems(menu.items);
  const auto target = static_cast<std::uint32_t>(index);
  out.push_back(
      {Message{app::SetMenu{target, menu.title,
                            static_cast<std::uint32_t>(items.size())}},
       nullptr});
  AppendItemBatches(ListOf::kMenu, target, items, out);
  // The lists of the submenu items follow, each named by its item's id.
  for (const Item &item : menu.items) {
    if (item.submenu) {
      AppendItemBatches(ListOf::kMenu, target, WireItems(item.items), out,
                        item.id);
    }
  }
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
