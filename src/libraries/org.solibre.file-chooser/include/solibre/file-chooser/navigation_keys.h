// The keys that move through folders (files-app R15, R18, R41; file-libraries
// R6): Super+Left and Super+Right through the history, Super+Shift+G to Go to
// Folder. Pure.
#ifndef SOLIBRE_FILE_CHOOSER_NAVIGATION_KEYS_H_
#define SOLIBRE_FILE_CHOOSER_NAVIGATION_KEYS_H_

#include <cstdint>

namespace solibre::filechooser {

/// The modifiers a key carries (toolkit-parts R5), as the keys need them: the
/// window's edge fills it from the key.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct HeldKeys {
  /// Whether Super is held.
  bool super = false;
  /// Whether Shift is held.
  bool shift = false;
  /// Alt or Ctrl.
  bool alt_or_ctrl = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What a key does to the folder shown.
enum class NavigationKey : std::uint8_t {
  kNone,     ///< Not a navigation key.
  kBack,     ///< Super+Left (files-app R18, R41).
  kForward,  ///< Super+Right (files-app R18, R41).
  kGoTo      ///< Super+Shift+G (files-app R15, file-libraries R6).
};

/// The navigation key a press of `keysym` is with `held` the modifiers it
/// carries. A binding whose modifiers aren't held is none, and Alt or Ctrl
/// held makes every key none.
[[nodiscard]] NavigationKey NavigationKeyOf(std::uint32_t keysym,
                                            HeldKeys held);

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_NAVIGATION_KEYS_H_
