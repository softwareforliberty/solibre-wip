// The keys that move through folders (files-app R15, R18, R41; file-libraries
// R6): Super+Left and Super+Right through the history, Super+Shift+G to Go to
// Folder. Pure.
#ifndef SOLIBRE_FILE_CHOOSER_NAVIGATION_KEYS_H_
#define SOLIBRE_FILE_CHOOSER_NAVIGATION_KEYS_H_

#include <cstdint>

#include <solibre/toolkit/modifiers.h>

namespace solibre::filechooser {

/// What a key does to the folder shown.
enum class NavigationKey : std::uint8_t {
  kNone,     ///< Not a navigation key.
  kBack,     ///< Super+Left (files-app R18, R41).
  kForward,  ///< Super+Right (files-app R18, R41).
  kGoTo      ///< Super+Shift+G (files-app R15, file-libraries R6).
};

/// The navigation key a press of `keysym` is with `held` the toolkit's
/// modifiers it carries (adoption R4). A binding whose modifiers aren't held
/// is none, and Alt or Ctrl held makes every key none.
[[nodiscard]] NavigationKey NavigationKeyOf(std::uint32_t keysym,
                                            toolkit::Modifiers held);

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_NAVIGATION_KEYS_H_
