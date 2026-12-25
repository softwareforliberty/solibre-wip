// An app's further menus, which the desktop draws in its menu bar after the
// app's own menu (desktop R22, R49, Toolkit API).
#ifndef SOLIBRE_TOOLKIT_MENU_H_
#define SOLIBRE_TOOLKIT_MENU_H_

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>

namespace solibre::toolkit {

class Application;
class Menu;

namespace detail {
class CoreAccess;
}  // namespace detail

/// An item of a menu. The menu owns it.
class SOLIBRE_TOOLKIT_EXPORT MenuItem final {
 public:
  MenuItem(const MenuItem &) = delete;
  MenuItem &operator=(const MenuItem &) = delete;
  MenuItem(MenuItem &&) = delete;
  MenuItem &operator=(MenuItem &&) = delete;
  ~MenuItem() = default;

  /// Sets the title: at most 64 bytes of display text. A rule broken gives
  /// its error and changes nothing, as for each of the calls that follow.
  [[nodiscard]] std::expected<void, Error> SetTitle(std::string title);
  /// Sets whether the item can be picked.
  [[nodiscard]] std::expected<void, Error> SetEnabled(bool enabled);
  /// Sets the item's shortcut: empty for none, or `Super+K` or
  /// `Super+Shift+K` for a letter or a digit `K`, not `Super+Q` or `Super+W`,
  /// and no other item's.
  [[nodiscard]] std::expected<void, Error> SetShortcut(std::string shortcut);
  /// Sets whether the item shows a check mark, `✓`. The first call, `true`
  /// or `false`, makes the item checkable for the rest of its life, and every
  /// item of its menu then keeps a place for the mark. Picking the item never
  /// changes its mark: the app sets it, usually from `OnPicked`.
  [[nodiscard]] std::expected<void, Error> SetChecked(bool checked);
  /// Whether the item is checked: false for one never checked.
  [[nodiscard]] bool IsChecked() const;
  /// Sets what runs, on the thread of the event loop, when the item is picked,
  /// by the pointer or its shortcut.
  void OnPicked(std::function<void()> handler);

 private:
  friend class Menu;

  MenuItem(Application &application, std::uint32_t id)
      : application_(&application), id_(id) {}

  Application *application_;
  std::uint32_t id_;
};

/// A further menu. The application owns it, and it owns its items.
class SOLIBRE_TOOLKIT_EXPORT Menu final {
 public:
  Menu(const Menu &) = delete;
  Menu &operator=(const Menu &) = delete;
  Menu(Menu &&) = delete;
  Menu &operator=(Menu &&) = delete;
  ~Menu();

  /// Adds an item after the others, with `shortcut` as `MenuItem` takes it,
  /// and gives a reference to it, or the rule that was broken.
  [[nodiscard]] std::expected<std::reference_wrapper<MenuItem>, Error> AddItem(
      std::string title, std::string shortcut = {});
  /// Adds a separator after the others.
  [[nodiscard]] std::expected<void, Error> AddSeparator();
  /// Sets the menu's title: 1 to 64 bytes of display text.
  [[nodiscard]] std::expected<void, Error> SetTitle(std::string title);
  /// Takes this menu away, and destroys it and its items; no other menu is
  /// removed. The later menus move up a place in the menu bar, and their
  /// objects stay valid. Call nothing of this menu or its items afterwards.
  void Remove();

 private:
  friend class Application;
  friend class detail::CoreAccess;

  Menu(Application &application, std::uint32_t key)
      : application_(&application), key_(key) {}

  Application *application_;
  std::uint32_t key_;
  std::vector<std::unique_ptr<MenuItem>> items_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_MENU_H_
