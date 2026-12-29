// What the System menu and an app's menu hold (desktop R24, R25): the items,
// their titles, shortcuts and whether each is enabled. Pure.
#ifndef SOLIBRE_DESKTOP_CORE_MENU_CONTENT_H_
#define SOLIBRE_DESKTOP_CORE_MENU_CONTENT_H_

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace solibre::desktop {

/// The id of a separator, which an item never has.
inline constexpr std::uint32_t kSeparatorItem = 0;

/// The ids of the items of the System menu and of the app menu.
inline constexpr std::uint32_t kAboutItem = 1;
inline constexpr std::uint32_t kSettingsItem = 2;
inline constexpr std::uint32_t kQuitItem = 3;

/// An item of a menu as the bar's menu window shows it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the views read.
struct Item {  // NOLINT(misc-no-recursion): copying copies the submenu's items
  std::uint32_t id = kSeparatorItem;
  std::string title;
  bool enabled = true;
  std::string shortcut;
  // Whether it shows its check mark, or none for an item that isn't checkable.
  std::optional<bool> checked = std::nullopt;
  // Whether it opens a submenu, which holds its items (file-tracking R29,
  // R36); none of them opens one.
  bool is_submenu = false;
  // NOLINTNEXTLINE(readability-redundant-member-init): the compiler asks for it
  std::vector<Item> submenu = {};

  // NOLINTNEXTLINE(misc-no-recursion): compares the submenu's items too
  [[nodiscard]] bool operator==(const Item &) const = default;
};

/// A menu as the bar's menu window shows it.
struct Menu {
  std::string title;
  std::vector<Item> items;

  [[nodiscard]] bool operator==(const Menu &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The System menu, `Solibre`, with its one item, `About Solibre` (R24).
[[nodiscard]] Menu SystemMenu();

/// The app menu of the app `name`: its About, which is disabled once the app
/// has `gone`, having no process to show it (toolkit-parts R32), Settings,
/// which is enabled only when the app `handles_settings`, and Quit, which
/// reads `Force Quit` while the app is `not_responding` (R25).
[[nodiscard]] Menu AppMenu(std::string_view name, bool handles_settings,
                           bool not_responding, bool gone);

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_CORE_MENU_CONTENT_H_
