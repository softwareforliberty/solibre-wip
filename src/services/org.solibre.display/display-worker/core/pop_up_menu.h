// A pop-up menu's scene, built by the worker from the items an app sent
// (toolkit-parts R24 to R28, ADR 0027): the look of the desktop's Menus, one
// builder for the desktop's menu windows and for an app's pop-ups, so hover
// and closing never wait on the app. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_POP_UP_MENU_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_POP_UP_MENU_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "menu_scroll.h"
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

  /// A desktop menu window's menu: as `Make`, and submenu items may stand
  /// among its items, which `CheckMenuWindowItems` accepts (R29, R36).
  [[nodiscard]] static std::expected<PopUpMenu, scene::Rule> MakeMenuWindow(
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

  /// Gives the menu `room` units of height, from its top down to the
  /// screen's bottom (R43): a menu taller than that builds only the items it
  /// shows, between arrow rows. Before `Build`; a menu given no room has all
  /// the room it needs.
  void Fit(double room);

  /// A scroll of the wheel or a finger by `dy` units over the menu.
  void Scroll(double dy);

  /// The pointer is `y` units below the menu's top at `now` (R43): on an
  /// arrow row, the items step toward it every 50 ms, which `Step` takes.
  void Rest(double y, std::int64_t now);

  /// Takes the step due at `now`, if one is, and says whether the menu is to
  /// be built again.
  [[nodiscard]] bool Step(std::int64_t now);

  /// When the next step is due; nothing when the pointer is on no arrow row.
  [[nodiscard]] std::optional<std::int64_t> NextDeadline() const;

  /// Whether the shown items or the arrow rows differ from the last `Build`'s:
  /// the menu is to be built again.
  [[nodiscard]] bool Stale() const;

  /// The item a press on `node` picks: that of the enabled item whose button
  /// the node is, as of the last `Build`. Nothing for a separator, a disabled
  /// item or any other node.
  [[nodiscard]] std::optional<std::uint32_t> Press(std::uint32_t node) const;

  /// The id of the submenu item whose button the node is, as of the last
  /// `Build`: an enabled one. A press on it picks nothing (R36).
  [[nodiscard]] std::optional<std::uint32_t> OpensSubmenu(
      std::uint32_t node) const;

  /// The items of the submenu item `item`; nothing for any other id.
  [[nodiscard]] std::optional<std::vector<scene::MenuItemSpec>> SubmenuOf(
      std::uint32_t item) const;

  /// A row of the shown items: the item's id, 0 for a separator, and whether
  /// it is an enabled submenu item.
  struct Row {
    std::uint32_t item = 0;
    bool opens_submenu = false;
    friend bool operator==(const Row &, const Row &) = default;
  };

  /// The row `y` units below the menu's top lies in, as the last `Build`
  /// shows it; nothing on the padding, an arrow row or past the items.
  [[nodiscard]] std::optional<Row> RowAt(double y) const;

  /// Holds `items` as the submenu of the submenu item `item`; false for any
  /// other id.
  [[nodiscard]] bool SetSubmenu(std::uint32_t item,
                                std::vector<scene::MenuItemSpec> items);

  /// The distance in units from the menu window's top to the top of the
  /// item `item` as the last `Build` shows it; nothing for an id that isn't
  /// shown (R36 puts a submenu's top level with it).
  [[nodiscard]] std::optional<double> TopOf(std::uint32_t item) const;

  /// The checked state a checkable item's button node holds, as of the last
  /// `Build` (toolkit-polish R50): true for a checked item, false for an
  /// unchecked one. Nothing for any other node.
  [[nodiscard]] std::optional<bool> CheckedState(std::uint32_t node) const;

  /// Whether the key closes the menu: Escape does.
  [[nodiscard]] static bool Closes(std::uint32_t keysym) {
    return keysym == kEscape;
  }

 private:
  /// What a build shows: the items `[first, end)` and the arrow rows.
  struct View {
    std::size_t first = 0;
    std::size_t end = 0;
    bool above = false;
    bool below = false;
  };

  explicit PopUpMenu(std::vector<scene::MenuItemSpec> items);

  /// Keeps what the item's button node means, as of the build.
  void Record(std::uint32_t button, const scene::MenuItemSpec &item);

  /// What the menu shows now, by its room and scroll.
  [[nodiscard]] View ViewNow() const;

  std::vector<scene::MenuItemSpec> items_;
  MenuScroll scroll_;
  /// The room's height, which the items are given 8 units of padding less of.
  double room_;
  View built_;
  /// The node the next build numbers its first by, and the column the last
  /// build made, which the next takes out; 0 before the first.
  std::uint32_t next_node_ = 1;
  std::uint32_t column_ = 0;
  /// The id of each enabled item, by its button's node.
  std::map<std::uint32_t, std::uint32_t> buttons_;
  /// The id of each enabled submenu item, by its button's node.
  std::map<std::uint32_t, std::uint32_t> submenus_;
  /// The checked state of each checkable item, by its button's node.
  std::map<std::uint32_t, bool> checked_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_POP_UP_MENU_H_
