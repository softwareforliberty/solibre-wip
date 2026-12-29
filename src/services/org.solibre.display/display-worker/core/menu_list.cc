#include "menu_list.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "protocol/app.h"
#include "scene/item_list.h"
#include "scene/menus.h"

namespace solibre::display {

namespace {

// The entries of a batch as the scene holds them; a problem for one that
// opens a submenu, which no list takes yet.
std::expected<std::vector<scene::MenuItemSpec>, std::string> SpecsOf(
    const protocol::app::MenuItems &batch) {
  std::vector<scene::MenuItemSpec> specs;
  specs.reserve(batch.items.size());
  for (const protocol::app::MenuItem &item : batch.items) {
    if (item.submenu) {
      return std::unexpected("a submenu's list is not taken yet");
    }
    specs.push_back({item.item, item.title, item.enabled, item.shortcut,
                     item.checkable, item.checked});
  }
  return specs;
}

}  // namespace

std::expected<void, std::string> MenuList::Begin(std::uint8_t kind,
                                                 std::uint32_t target,
                                                 std::uint32_t count) {
  if (gathering_) {
    return std::unexpected("a list of menu items begins while another is open");
  }
  gathering_ = Open{kind, target, count, scene::ItemList(count, can_hold_)};
  return {};
}

std::expected<void, std::string> MenuList::Add(
    const protocol::app::MenuItems &batch) {
  if (!gathering_ || batch.kind != gathering_->kind ||
      batch.target != gathering_->target || batch.list != 0) {
    return std::unexpected("menu-items is of no list that has begun");
  }
  if (batch.count != gathering_->count) {
    return std::unexpected("menu-items gives another count than its list");
  }
  if (gathering_->dropped) {
    return {};
  }
  const auto specs = SpecsOf(batch);
  if (!specs) {
    return std::unexpected(specs.error());
  }
  const auto added = gathering_->items.Add(*specs);
  if (added) {
    return {};
  }
  if (added.error() == scene::ListFault::kCount) {
    return std::unexpected("menu-items passes the count of its list");
  }
  gathering_->dropped = true;
  return {};
}

std::expected<std::optional<std::vector<scene::MenuItemSpec>>, std::string>
MenuList::End(const protocol::app::MenuItemsEnd &end) {
  if (!gathering_ || end.kind != gathering_->kind ||
      end.target != gathering_->target || end.list != 0) {
    return std::unexpected("menu-items-end is of no list that has begun");
  }
  const bool dropped = gathering_->dropped;
  auto whole = gathering_->items.Finish();
  gathering_.reset();
  if (dropped) {
    return std::nullopt;
  }
  if (!whole) {
    return std::unexpected("menu-items-end comes before its list is whole");
  }
  return std::move(*whole);
}

}  // namespace solibre::display
