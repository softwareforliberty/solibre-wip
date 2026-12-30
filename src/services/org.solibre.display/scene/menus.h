// An app's further menus and the rules of their Limits (desktop R22, R29,
// R49), as plain types and predicates the toolkit refuses with, the worker
// rejects with and the core reads. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_MENUS_H_
#define SOLIBRE_DISPLAY_SCENE_MENUS_H_

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Our own header, which is not the C library's.
#include "limits.h"  // NOLINT(modernize-deprecated-headers)
#include "rules.h"

namespace solibre::display::scene {

/// A shortcut: its key (`A` to `Z`, `0` to `9`) and whether Shift is held
/// too, besides Super.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the matcher compares.
struct Shortcut {
  char key = 0;
  bool shift = false;
  friend bool operator==(const Shortcut &, const Shortcut &) = default;
};

/// An item of a menu. A separator has item 0 and no title.
// NOLINTNEXTLINE(misc-no-recursion): copying copies the submenu items
struct MenuItemSpec {
  std::uint32_t item = 0;
  std::string title;
  bool enabled = true;
  /// Empty, or text `ParseShortcut` takes.
  std::string shortcut;
  /// Whether the item has a check mark to show or hide (toolkit-polish R46).
  bool checkable = false;
  /// Whether the mark shows (toolkit-showcase R25); a rule broken unless the
  /// item is checkable.
  bool checked = false;
  /// Whether the item opens a submenu (file-tracking R29); `submenu` holds
  /// its items, none of which is a submenu.
  bool is_submenu = false;
  // The initializer keeps -Wmissing-field-initializers quiet.
  // NOLINTNEXTLINE(readability-redundant-member-init)
  std::vector<MenuItemSpec> submenu = {};
  // NOLINTNEXTLINE(misc-no-recursion): compares the submenu items too
  friend bool operator==(const MenuItemSpec &, const MenuItemSpec &) = default;
};

struct MenuSpec {
  std::string title;
  std::vector<MenuItemSpec> items;
  friend bool operator==(const MenuSpec &, const MenuSpec &) = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// An item as a protocol's `menu-item` carries it, the app protocol's or the
/// worker's, which have the same fields.
template <typename Wire>
concept WireMenuItem = requires(const Wire &wire) {
  { wire.item } -> std::convertible_to<std::uint32_t>;
  { wire.title } -> std::convertible_to<std::string>;
  { wire.enabled } -> std::convertible_to<bool>;
  { wire.shortcut } -> std::convertible_to<std::string>;
  { wire.checkable } -> std::convertible_to<bool>;
  { wire.checked } -> std::convertible_to<bool>;
  { wire.submenu } -> std::convertible_to<bool>;
};

/// The item that a protocol's `menu-item` is, which opens a submenu when the
/// wire's marks it; the submenu's items come apart.
template <WireMenuItem Wire>
[[nodiscard]] MenuItemSpec SpecOfWire(const Wire &wire) {
  return {.item = wire.item,
          .title = wire.title,
          .enabled = wire.enabled,
          .shortcut = wire.shortcut,
          .checkable = wire.checkable,
          .checked = wire.checked,
          .is_submenu = wire.submenu};
}

/// Valid UTF-8 holding no control character and no bidi embedding, override
/// or isolate character (U+202A to U+202E, U+2066 to U+2069).
[[nodiscard]] bool IsDisplayText(std::string_view text);

/// `Super+K` or `Super+Shift+K`, `K` from `A` to `Z` or `0` to `9`, other
/// than `Super+Q` and `Super+W`. `Rule::kShortcutInvalid` for any other text.
[[nodiscard]] std::expected<Shortcut, Rule> ParseShortcut(
    std::string_view text);

/// An app's further menus and whether it handles Settings.
///
/// The set checks no Limits rule as it is built, so the toolkit, which
/// stages changes whole, and the worker, which takes them one message at a
/// time, check the same predicate, `CheckMenus`, over the same whole.
class AppMenus {
 public:
  /// Replaces menu `index`, or adds one at the end when `index` is the
  /// count. Returns false, changing nothing, past the count.
  [[nodiscard]] bool Set(std::size_t index, MenuSpec spec);
  /// Puts `items` in the submenu of the item `item` of menu `index`, which
  /// no other item or menu feels. Returns false, changing nothing, when no
  /// such menu holds a submenu item of that id.
  [[nodiscard]] bool SetSubmenu(std::size_t index, std::uint32_t item,
                                std::vector<MenuItemSpec> items);
  /// Removes menu `index` and every later one.
  void RemoveFrom(std::size_t index);
  void SetSettings(bool handles) { settings_ = handles; }

  [[nodiscard]] const std::vector<MenuSpec> &Menus() const { return menus_; }
  [[nodiscard]] bool Settings() const { return settings_; }

  /// The item with this id, enabled or not. A separator is never found.
  [[nodiscard]] const MenuItemSpec *Find(std::uint32_t item) const;
  /// The id of the enabled item whose shortcut is `shortcut`.
  [[nodiscard]] std::optional<std::uint32_t> Match(
      const Shortcut &shortcut) const;

  friend bool operator==(const AppMenus &, const AppMenus &) = default;

 private:
  std::vector<MenuSpec> menus_;
  bool settings_ = false;
};

/// The menu look's sizes, in units (desktop Menus), which the scene worker
/// builds a menu with and the core checks a pop-up's size against: an item
/// 24 high, a separator 9, padding 4 round the items, and a width from 160 up
/// to 480 (toolkit-parts R24).
inline constexpr int kMenuItemHeight = 24;
inline constexpr int kMenuSeparatorHeight = 9;
inline constexpr int kMenuPadding = 4;
inline constexpr int kMenuLeastWidth = 160;
inline constexpr int kMenuMostWidth = 480;
/// The column before every title of a pop-up that has a checked item, which
/// holds the check mark (toolkit-showcase R25).
inline constexpr int kMenuCheckColumn = 16;
/// Whether a menu keeps the check gutter: it holds a checkable item
/// (toolkit-polish R48), the one statement of the rule.
[[nodiscard]] bool HasCheckGutter(const std::vector<MenuItemSpec> &items);

/// A pop-up menu's items (R24, R26): 1 to 32, titles 1 to 64 bytes of display
/// text and a separator's empty, ids to 2,147,483,647 and each held by one
/// item, and shortcut texts of display text at most 16 bytes, which bind no
/// key. The first rule broken, in the order of the items.
[[nodiscard]] Check CheckPopUpItems(const std::vector<MenuItemSpec> &items);

/// A desktop menu window's items (R29, R36): those of a pop-up, and a
/// submenu item may stand among them, with no shortcut and plain items of its
/// own, ids held once across the menu and its submenus. The first rule
/// broken, in the order of the items.
[[nodiscard]] Check CheckMenuWindowItems(
    const std::vector<MenuItemSpec> &items);

/// One batch of a menu's list (file-tracking R42), checked alone, since the
/// display core holds no menu to check it against: each item's id and title,
/// its shortcut when it has one, and a submenu item's shortcut and nesting.
/// Ids and shortcuts held once across the whole set are not checked here.
/// `in_submenu` is whether the batch is a submenu's list. The first rule
/// broken, in the order of the items.
[[nodiscard]] Check CheckItemBatch(std::span<const MenuItemSpec> batch,
                                   bool in_submenu);

/// The head of menu `index` of a set (file-tracking R42): there are at most 8
/// menus, and a title is 1 to 64 bytes of display text.
[[nodiscard]] Check CheckMenuHead(std::size_t index, std::string_view title);

/// Every Limits rule over the whole set: at most 8 menus, items with titles
/// and ids, shortcuts valid, and ids and shortcuts held by one
/// item each across all the menus. The first rule broken, in the order
/// of the menus.
[[nodiscard]] Check CheckMenus(const AppMenus &menus);

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_SCENE_MENUS_H_
