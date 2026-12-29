// Reads the menus the toolkit sent as a test wants them: each `set-menu`,
// `open-pop-up` or menu window's `create-window` with the entries of the
// `menu-items` batches that followed it (file-tracking R42).
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_MENU_LISTS_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_MENU_LISTS_H_

#include <cstdint>
#include <variant>
#include <vector>

#include "core/ports.h"
#include "protocol/app.h"

namespace solibre::toolkit::testing {

/// A `set-menu`, `open-pop-up` or menu window's `create-window` and the
/// entries of the batches that followed it.
template <typename Begin>
struct Listed : Begin {
  std::vector<display::protocol::app::MenuItem> items;
};

/// The `Begin` messages of `messages`, in order, each holding the entries of
/// the batches of `kind` (0 menu, 1 menu window, 2 pop-up) that followed it,
/// of its own list: a submenu's batches (`list` not 0) are left out.
template <typename Begin>
[[nodiscard]] std::vector<Listed<Begin>> Gathered(
    const std::vector<detail::Message> &messages, std::uint8_t kind) {
  namespace app = display::protocol::app;
  std::vector<Listed<Begin>> begun;
  for (const detail::Message &message : messages) {
    if (const auto *one = std::get_if<Begin>(&message)) {
      begun.push_back(Listed<Begin>{*one, {}});
    } else if (const auto *batch = std::get_if<app::MenuItems>(&message);
               batch != nullptr && batch->kind == kind && batch->list == 0 &&
               !begun.empty()) {
      begun.back().items.insert(begun.back().items.end(), batch->items.begin(),
                                batch->items.end());
    }
  }
  return begun;
}

/// The `set-menu` messages of `messages`, each with its list.
[[nodiscard]] inline std::vector<Listed<display::protocol::app::SetMenu>>
GatheredMenus(const std::vector<detail::Message> &messages) {
  return Gathered<display::protocol::app::SetMenu>(messages, 0);
}

/// The `create-window` messages of `messages`, each with its menu window's
/// list.
[[nodiscard]] inline std::vector<Listed<display::protocol::app::CreateWindow>>
GatheredWindows(const std::vector<detail::Message> &messages) {
  return Gathered<display::protocol::app::CreateWindow>(messages, 1);
}

/// The `open-pop-up` messages of `messages`, each with its list.
[[nodiscard]] inline std::vector<Listed<display::protocol::app::OpenPopUp>>
GatheredPopUps(const std::vector<detail::Message> &messages) {
  return Gathered<display::protocol::app::OpenPopUp>(messages, 2);
}

/// The menus a flush gave, as `GatheredMenus` reads them.
[[nodiscard]] inline std::vector<Listed<display::protocol::app::SetMenu>>
GatheredMenus(const std::vector<detail::Outbound> &sent) {
  std::vector<detail::Message> messages;
  messages.reserve(sent.size());
  for (const detail::Outbound &outbound : sent) {
    messages.push_back(outbound.message);
  }
  return GatheredMenus(messages);
}

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_MENU_LISTS_H_
