// The keys Files acts on itself (files-app R4, R6, R15, R18, R24, R30, R41):
// the command each key is, by the modifiers the key carries (toolkit-parts R5),
// while no field takes it. Home, End, the pages and the search are the list's
// (toolkit-parts R9). Pure.
#ifndef SOLIBRE_FILES_CORE_KEYS_H_
#define SOLIBRE_FILES_CORE_KEYS_H_

#include <cstdint>

namespace solibre::files {

/// The modifiers a key carries (toolkit-parts R5), as the keys need them: the
/// window's edge fills it from the key.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct HeldKeys {
  bool super = false;
  bool shift = false;
  /// Alt or Ctrl.
  bool alt_or_ctrl = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What a key is to a folder window.
enum class KeyCommand : std::uint8_t {
  kNone,         ///< Nothing of Files': the view or a field takes it.
  kRename,       ///< F2 or Enter (R4).
  kCloseField,   ///< Escape with a rename or Go to Folder field open (R6, R15).
  kClearFilter,  ///< Escape with the filter field focused (R30).
  kMoveToTrash,  ///< Super+BackSpace (R7, R41).
  kToggleHidden,  ///< Super+Shift+`.` (R24, R41).
  kBack,          ///< Super+Left (R18, R41).
  kForward        ///< Super+Right (R18, R41).
};

/// The command of a press of `keysym` with `held` the modifiers it carries,
/// while `open_field` says a rename or Go to Folder field is open and
/// `filter_focused` that the filter field has the focus. No key is Files' own
/// while a field takes it, but Escape.
[[nodiscard]] KeyCommand KeyCommandOf(std::uint32_t keysym, HeldKeys held,
                                      bool open_field, bool filter_focused);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_KEYS_H_
