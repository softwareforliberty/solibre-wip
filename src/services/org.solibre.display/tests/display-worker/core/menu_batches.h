// Sends an app's menu lists to the worker as it takes them (file-tracking
// R42): a test writes a `set-menu`, a menu window's `create-window` or an
// `open-pop-up` with its items, and `InBatches` turns it into the begin with
// its count, the `menu-items` batches and the end.
#ifndef TESTS_DISPLAY_WORKER_CORE_MENU_BATCHES_H_
#define TESTS_DISPLAY_WORKER_CORE_MENU_BATCHES_H_

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "protocol/app.h"

namespace solibre::display::testing {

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
        kind, target, 0, static_cast<std::uint32_t>(items.size()),
        std::vector<app::MenuItem>(
            items.begin() + static_cast<std::ptrdiff_t>(from),
            items.begin() + static_cast<std::ptrdiff_t>(from + size))});
  }
  out.emplace_back(app::MenuItemsEnd{kind, target, 0});
}

}  // namespace menu_batches_detail

/// The messages that send `message` when it is a `set-menu`, a menu window's
/// `create-window` or an `open-pop-up`, whose items go to batches: the begin
/// with its count, the batches and the end. None for any other message.
[[nodiscard]] inline std::optional<std::vector<protocol::app::FromApp>>
InBatches(const protocol::app::FromApp &message) {
  namespace app = protocol::app;
  std::vector<app::FromApp> out;
  if (const auto *set = std::get_if<app::SetMenu>(&message)) {
    app::SetMenu begin = *set;
    begin.items.clear();
    begin.count = static_cast<std::uint32_t>(set->items.size());
    out.emplace_back(std::move(begin));
    menu_batches_detail::AppendList(0, set->menu, set->items, out);
  } else if (const auto *open = std::get_if<app::OpenPopUp>(&message)) {
    app::OpenPopUp begin = *open;
    begin.items.clear();
    begin.count = static_cast<std::uint32_t>(open->items.size());
    out.emplace_back(std::move(begin));
    menu_batches_detail::AppendList(2, open->pop_up, open->items, out);
  } else if (const auto *window = std::get_if<app::CreateWindow>(&message);
             window != nullptr && window->kind == app::WindowKind::kMenu) {
    app::CreateWindow begin = *window;
    begin.items.clear();
    begin.count = static_cast<std::uint32_t>(window->items.size());
    out.emplace_back(std::move(begin));
    menu_batches_detail::AppendList(1, window->window, window->items, out);
  } else {
    return std::nullopt;
  }
  return out;
}

}  // namespace solibre::display::testing

#endif  // TESTS_DISPLAY_WORKER_CORE_MENU_BATCHES_H_
