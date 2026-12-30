// Sends an app's menu lists to the worker as it takes them (file-tracking
// R42): a test writes a `Listed` of a `set-menu`, a menu window's
// `create-window` or an `open-pop-up` and its items, and `InBatches` turns it
// into the head with its count, the `menu-items` batches and the end.
#ifndef TESTS_DISPLAY_WORKER_CORE_MENU_BATCHES_H_
#define TESTS_DISPLAY_WORKER_CORE_MENU_BATCHES_H_

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

#include "protocol/app.h"

namespace solibre::display::testing {

/// A `set-menu`, a menu window's `create-window` or an `open-pop-up` (its
/// `count` is set when sent), and the items of its list.
struct Listed {
  std::variant<protocol::app::SetMenu, protocol::app::OpenPopUp,
               protocol::app::CreateWindow>
      head;
  std::vector<protocol::app::MenuItem> items;
};

namespace menu_batches_detail {

namespace app = protocol::app;

// The batches and the end of `items`, a list of the kind (0 menu, 1 menu
// window, 2 pop-up) of `target`, appended to `out`.
inline void AppendList(std::uint8_t kind, std::uint32_t target,
                       const std::vector<app::MenuItem> &items,
                       std::vector<app::FromApp> &out) {
  constexpr std::size_t kMostPerBatch = 32;
  for (std::size_t from = 0; from < items.size(); from += kMostPerBatch) {
    const std::size_t size = std::min(kMostPerBatch, items.size() - from);
    out.emplace_back(app::MenuItems{
        .kind = kind,
        .target = target,
        .list = 0,
        .count = static_cast<std::uint32_t>(items.size()),
        .items = std::vector<app::MenuItem>(
            items.begin() + static_cast<std::ptrdiff_t>(from),
            items.begin() + static_cast<std::ptrdiff_t>(from + size))});
  }
  out.emplace_back(
      app::MenuItemsEnd{.kind = kind, .target = target, .list = 0});
}

}  // namespace menu_batches_detail

/// The messages that send `listed`: its head with the count of its items, the
/// batches and the end.
[[nodiscard]] inline std::vector<protocol::app::FromApp> InBatches(
    const Listed &listed) {
  namespace app = protocol::app;
  const auto count = static_cast<std::uint32_t>(listed.items.size());
  std::vector<app::FromApp> out;
  std::visit([&out](const auto &head) { out.emplace_back(head); }, listed.head);
  if (auto *set = std::get_if<app::SetMenu>(&out.back())) {
    set->count = count;
    menu_batches_detail::AppendList(0, set->menu, listed.items, out);
  } else if (auto *open = std::get_if<app::OpenPopUp>(&out.back())) {
    open->count = count;
    menu_batches_detail::AppendList(2, open->pop_up, listed.items, out);
  } else if (auto *window = std::get_if<app::CreateWindow>(&out.back());
             window != nullptr && window->kind == app::WindowKind::kMenu) {
    window->count = count;
    menu_batches_detail::AppendList(1, window->window, listed.items, out);
  }
  return out;
}

}  // namespace solibre::display::testing

#endif  // TESTS_DISPLAY_WORKER_CORE_MENU_BATCHES_H_
