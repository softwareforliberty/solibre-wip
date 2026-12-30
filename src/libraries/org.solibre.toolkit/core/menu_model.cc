#include "menu_model.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>

#include "item_batches.h"
#include "ports.h"
#include "protocol/app.h"
#include "scene/menus.h"
#include "scene/rules.h"
#include "window_model.h"

namespace solibre::toolkit::detail {

namespace {

namespace app = display::protocol::app;
namespace scene = display::scene;

// An item of the model as the wire carries it: checkable when it has a check,
// and with its submenu's items apart. A template, as `Item` is
// `MenuModel::Item`, which only the model names.
template <typename Item>
app::MenuItem WireItemOf(const Item &item) {
  return {.item = item.id,
          .title = item.title,
          .enabled = item.enabled,
          .shortcut = item.shortcut,
          .checkable = item.checked.has_value(),
          .checked = item.checked.value_or(false),
          .submenu = item.submenu};
}

}  // namespace

std::vector<app::MenuItem> MenuModel::WireItems(
    const std::vector<Item> &items) {
  std::vector<app::MenuItem> wire;
  wire.reserve(items.size());
  for (const Item &item : items) {
    wire.push_back(WireItemOf(item));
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
      return Place{.menu = menu,
                   .item = static_cast<std::size_t>(found - items.begin())};
    }
    for (std::size_t each = 0; each < items.size(); ++each) {
      const auto &inner = items.at(each).items;
      const auto in = std::ranges::find(inner, id, &Item::id);
      if (in != inner.end()) {
        return Place{.menu = menu,
                     .item = static_cast<std::size_t>(in - inner.begin()),
                     .in_submenu = each};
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

std::expected<MenuModel::List, Error> MenuModel::ListFor(
    std::uint32_t key, std::uint32_t submenu) {
  const auto index = IndexOf(key);
  if (!index) {
    return std::unexpected(Error::kMenuItemInvalid);
  }
  Menu &menu = menus_.at(*index);
  if (submenu == 0) {
    return List{.menu = &menu, .items = &menu.items, .in_submenu = false};
  }
  const auto holder = std::ranges::find(menu.items, submenu, &Item::id);
  if (holder == menu.items.end() || !holder->submenu) {
    return std::unexpected(Error::kMenuItemInvalid);
  }
  return List{.menu = &menu, .items = &holder->items, .in_submenu = true};
}

std::expected<void, Error> MenuModel::CheckEntry(const Item &item,
                                                 bool in_submenu) const {
  const scene::MenuItemSpec spec = scene::SpecOfWire(WireItemOf(item));
  if (const auto checked = Mapped(scene::CheckItemBatch(
          std::span<const scene::MenuItemSpec>(&spec, 1), in_submenu));
      !checked) {
    return checked;
  }
  if (item.shortcut.empty()) {
    return {};
  }
  // The batch check parsed it already.
  const auto parsed = scene::ParseShortcut(item.shortcut);
  if (!parsed) {
    return std::unexpected(Error::kShortcutInvalid);
  }
  const auto held = shortcuts_.find({parsed->key, parsed->shift});
  if (held != shortcuts_.end() && held->second != item.id) {
    return std::unexpected(ErrorFor(scene::Rule::kShortcutRepeated));
  }
  return {};
}

std::expected<MenuModel::Room, Error> MenuModel::Take(std::size_t bytes) const {
  return Room::Take(*memory_, bytes);
}

std::size_t MenuModel::BytesOf(const Item &item) {
  return sizeof(Item) + item.title.size() + item.shortcut.size();
}

void MenuModel::HoldShortcut(std::uint32_t id, const std::string &shortcut) {
  if (const auto parsed = scene::ParseShortcut(shortcut)) {
    shortcuts_[{parsed->key, parsed->shift}] = id;
  }
}

void MenuModel::LetGo(std::uint32_t id, const std::string &shortcut) {
  const auto parsed = scene::ParseShortcut(shortcut);
  if (!parsed) {
    return;
  }
  const auto held = shortcuts_.find({parsed->key, parsed->shift});
  if (held != shortcuts_.end() && held->second == id) {
    shortcuts_.erase(held);
  }
}

void MenuModel::LetGoOf(const Item &item) {
  LetGo(item.id, item.shortcut);
  for (const Item &inner : item.items) {
    LetGo(inner.id, inner.shortcut);
  }
}

std::expected<std::uint32_t, Error> MenuModel::AddMenu(std::string title) {
  if (const auto checked = Mapped(scene::CheckMenuHead(menus_.size(), title));
      !checked) {
    return std::unexpected(checked.error());
  }
  auto room = Take(sizeof(Menu) + title.size());
  if (!room) {
    return std::unexpected(room.error());
  }
  const std::uint32_t key = next_key_++;
  dirty_.insert(key);
  menus_.push_back({.key = key,
                    .title = std::move(title),
                    .items = {},
                    .room = *std::move(room)});
  return key;
}

std::expected<void, Error> MenuModel::SetMenuTitle(std::uint32_t key,
                                                   std::string title) {
  const auto index = IndexOf(key);
  if (!index) {
    return std::unexpected(Error::kMenuTitleInvalid);
  }
  if (const auto checked = Mapped(scene::CheckMenuHead(*index, title));
      !checked) {
    return checked;
  }
  auto room = Take(sizeof(Menu) + title.size());
  if (!room) {
    return std::unexpected(room.error());
  }
  Menu &menu = menus_.at(*index);
  menu.title = std::move(title);
  menu.room = *std::move(room);
  dirty_.insert(key);
  return {};
}

void MenuModel::RemoveMenu(std::uint32_t key) {
  const auto index = IndexOf(key);
  if (!index) {
    return;
  }
  for (const Item &item : menus_.at(*index).items) {
    LetGoOf(item);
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
  return AddEntry(key, submenu,
                  {.id = next_item_,
                   .title = std::move(title),
                   .enabled = true,
                   .shortcut = std::move(shortcut),
                   .handler = nullptr,
                   .checked = std::nullopt});
}

std::expected<std::uint32_t, Error> MenuModel::AddEntry(std::uint32_t key,
                                                        std::uint32_t submenu,
                                                        Item entry) {
  const auto list = ListFor(key, submenu);
  if (!list) {
    return std::unexpected(list.error());
  }
  if (const auto checked = CheckEntry(entry, list->in_submenu); !checked) {
    return std::unexpected(checked.error());
  }
  auto room = Take(BytesOf(entry));
  if (!room) {
    return std::unexpected(room.error());
  }
  entry.room = *std::move(room);
  const std::uint32_t id = entry.id;
  HoldShortcut(id, entry.shortcut);
  list->items->push_back(std::move(entry));
  dirty_.insert(key);
  if (id != 0) {
    ++next_item_;
  }
  return id;
}

std::expected<void, Error> MenuModel::AddSeparator(std::uint32_t key,
                                                   std::uint32_t submenu) {
  return AddEntry(key, submenu,
                  {.id = 0,
                   .title = {},
                   .enabled = true,
                   .shortcut = {},
                   .handler = nullptr,
                   .checked = std::nullopt})
      .transform([](std::uint32_t) {});
}

std::expected<std::uint32_t, Error> MenuModel::AddSubmenu(std::uint32_t key,
                                                          std::string title) {
  return AddEntry(key, 0,
                  {.id = next_item_,
                   .title = std::move(title),
                   .enabled = true,
                   .shortcut = {},
                   .handler = nullptr,
                   .checked = std::nullopt,
                   .submenu = true});
}

std::expected<void, Error> MenuModel::RemoveAt(std::uint32_t key,
                                               std::size_t index,
                                               std::uint32_t submenu) {
  const auto list = ListFor(key, submenu);
  if (!list) {
    return std::unexpected(list.error());
  }
  if (index >= list->items->size()) {
    return std::unexpected(Error::kOutOfRange);
  }
  const auto at = list->items->begin() + static_cast<std::ptrdiff_t>(index);
  LetGoOf(*at);
  list->items->erase(at);
  dirty_.insert(key);
  return {};
}

template <typename Change>
std::expected<void, Error> MenuModel::EditItem(std::uint32_t id,
                                               const Change &change) {
  const auto place = Find(id);
  if (!place) {
    return std::unexpected(Error::kMenuItemInvalid);
  }
  Menu &menu = menus_.at(place->menu);
  Item &item = At(menu, *place);
  Look before{.title = item.title,
              .enabled = item.enabled,
              .shortcut = item.shortcut,
              .checked = item.checked};
  change(item);
  const auto undo = [&item, &before] {
    item.title = std::move(before.title);
    item.enabled = before.enabled;
    item.shortcut = std::move(before.shortcut);
    item.checked = before.checked;
  };
  if (const auto checked = CheckEntry(item, place->in_submenu.has_value());
      !checked) {
    undo();
    return checked;
  }
  auto room = Take(BytesOf(item));
  if (!room) {
    undo();
    return std::unexpected(room.error());
  }
  if (item.shortcut != before.shortcut) {
    LetGo(id, before.shortcut);
    HoldShortcut(id, item.shortcut);
  }
  item.room = *std::move(room);
  dirty_.insert(menu.key);
  return {};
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
  out.push_back({.message = Message{app::SetMenu{
                     .menu = target,
                     .title = menu.title,
                     .count = static_cast<std::uint32_t>(items.size())}},
                 .pixels = nullptr});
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
    out.push_back({.message = Message{app::RemoveMenu{
                       static_cast<std::uint32_t>(*removed_from_)}},
                   .pixels = nullptr});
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
    out.push_back(
        {.message = Message{app::SetApp{settings_}}, .pixels = nullptr});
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
    out.push_back({.message = Message{app::SetApp{true}}, .pixels = nullptr});
  }
  dirty_.clear();
  removed_from_.reset();
  told_ = menus_.size();
  settings_dirty_ = false;
  return out;
}

}  // namespace solibre::toolkit::detail
