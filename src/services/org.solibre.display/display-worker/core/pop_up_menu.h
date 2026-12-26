// A pop-up menu's scene, built by the worker from the items an app sent
// (toolkit-parts R24 to R28, ADR 0027): the look of the desktop's Menus, one
// builder for the desktop's menu windows and for an app's pop-ups, so hover
// and closing never wait on the app. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_POP_UP_MENU_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_POP_UP_MENU_H_

#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "protocol/app.h"
#include "scene/menus.h"
#include "scene/rules.h"

namespace solibre::display {

class PopUpMenu {
 public:
  /// Escape's keysym.
  static constexpr std::uint32_t kEscape = 0xff1b;

  /// A menu of the items, in the order given, when `CheckPopUpItems` accepts
  /// them (an item with id 0 is a separator); else the rule they break.
  [[nodiscard]] static std::expected<PopUpMenu, scene::Rule> Make(
      std::vector<scene::MenuItemSpec> items);

  /// As `Make`, from the items of an `open-pop-up` or a `create-window`.
  [[nodiscard]] static std::expected<PopUpMenu, scene::Rule> FromWire(
      const std::vector<protocol::app::MenuItem> &items);

  /// The messages that build the menu's scene in `window`: node 0 is the
  /// root, and the nodes after it are numbered in the order they are added.
  /// The menu is at most `kMaxPopUpWidth` wide; a title, then a shortcut,
  /// that doesn't fit ends in an ellipsis. Each button's id is recorded as
  /// it is added, for `Press`.
  [[nodiscard]] std::vector<protocol::app::FromApp> Build(std::uint32_t window);

  /// The item a press on `node` picks: that of the enabled item whose button
  /// the node is, as of the last `Build`. Nothing for a separator, a disabled
  /// item or any other node.
  [[nodiscard]] std::optional<std::uint32_t> Press(std::uint32_t node) const;

  /// The checked state a checkable item's button node holds, as of the last
  /// `Build` (toolkit-polish R50): true for a checked item, false for an
  /// unchecked one. Nothing for any other node.
  [[nodiscard]] std::optional<bool> CheckedState(std::uint32_t node) const;

  /// Whether the key closes the menu: Escape does.
  [[nodiscard]] static bool Closes(std::uint32_t keysym) {
    return keysym == kEscape;
  }

 private:
  explicit PopUpMenu(std::vector<scene::MenuItemSpec> items)
      : items_(std::move(items)) {}

  std::vector<scene::MenuItemSpec> items_;
  /// The id of each enabled item, by its button's node.
  std::map<std::uint32_t, std::uint32_t> buttons_;
  /// The checked state of each checkable item, by its button's node.
  std::map<std::uint32_t, bool> checked_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_POP_UP_MENU_H_
