// The desktop's key shortcuts (desktop R29): the core tracks which modifiers
// are held from the presses and releases it reads, and takes the presses of
// Super+Q, Super+W, Super+, and the focused app's items before any window
// would get them, with their repeats and releases. Ctrl is never taken. It
// also tells the modifiers held, which each pointer and scroll message carries
// to a worker (canvas-slider R6, R22).
// Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SHORTCUTS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SHORTCUTS_H_

#include <cstdint>
#include <map>
#include <optional>
#include <set>

#include "input_events.h"
#include "menu_shortcuts.h"

namespace solibre::display {

/// The shortcut key a keysym is: `A` to `Z` (a lower-case letter folded),
/// `0` to `9`, or `,`; nothing for any other keysym.
[[nodiscard]] std::optional<char> ShortcutKeyOf(std::uint32_t keysym);

/// What a taken press does.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the caller reads.
struct ShortcutAction {
  enum class Kind : std::uint8_t { kQuit, kCloseWindow, kSettings, kPick };
  Kind kind = Kind::kQuit;
  /// The picked item's id, for `kPick`.
  std::uint32_t item = 0;
};

/// What the focused app and window allow, given with each key.
struct ShortcutFocus {
  /// The focused app's menu shortcuts, or null with no focused app.
  const MenuShortcuts *shortcuts = nullptr;
  /// Whether the focused app handles Settings.
  bool settings = false;
  /// Whether a window has keyboard focus.
  bool window = false;
};

/// What the shortcuts made of one event: whether it is taken (it goes no
/// further), and for a taken press, what it does. A repeat or a release of a
/// taken press is taken and does nothing.
struct ShortcutResult {
  bool taken = false;
  std::optional<ShortcutAction> action;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class Shortcuts {
 public:
  /// Gives a key event to the shortcuts; any other event is not taken.
  [[nodiscard]] ShortcutResult OnKey(const InputEvent &event,
                                     const ShortcutFocus &focus);

  /// The modifiers held now, as the worker's protocol sends them (canvas-slider
  /// R6, R22): 1 Super, 2 Shift, 4 Alt, 8 Ctrl. Either key of a pair sets its
  /// bit.
  [[nodiscard]] std::uint8_t HeldModifiers() const;

 private:
  enum class Modifier : std::uint8_t { kSuper, kShift, kCtrl, kAlt };

  /// The modifier a key is, if it is one of the four.
  [[nodiscard]] static std::optional<Modifier> ModifierOf(std::uint32_t keysym);
  void Track(const KeyPress &press);
  /// Whether Super is held, and neither Control nor Alt.
  [[nodiscard]] bool SuperAlone() const;
  [[nodiscard]] std::optional<ShortcutAction> Match(
      const KeyPress &press, const ShortcutFocus &focus) const;
  [[nodiscard]] bool Held(Modifier modifier) const;

  /// The modifier each held key is, by its code.
  std::map<std::uint32_t, Modifier> held_;
  /// The keys whose press was taken, until their release.
  std::set<std::uint32_t> taken_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SHORTCUTS_H_
