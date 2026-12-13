// An app's further menus and the rules of their Limits (desktop R22, R29,
// R49), as plain types and predicates the toolkit refuses with, the worker
// rejects with and the core reads. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_MENUS_H_
#define SOLIBRE_DISPLAY_SCENE_MENUS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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
struct MenuItemSpec {
  std::uint32_t item = 0;
  std::string title;
  bool enabled = true;
  /// Empty, or text `ParseShortcut` takes.
  std::string shortcut;
  friend bool operator==(const MenuItemSpec &, const MenuItemSpec &) = default;
};

struct MenuSpec {
  std::string title;
  std::vector<MenuItemSpec> items;
  friend bool operator==(const MenuSpec &, const MenuSpec &) = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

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

/// Every Limits rule over the whole set: at most 8 menus of at most 32
/// items, titles and ids, shortcuts valid, and ids and shortcuts held by one
/// item each across all the menus. The first rule broken, in the order
/// of the menus.
[[nodiscard]] Check CheckMenus(const AppMenus &menus);

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_SCENE_MENUS_H_
