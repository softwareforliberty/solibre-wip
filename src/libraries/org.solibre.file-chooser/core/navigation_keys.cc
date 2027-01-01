#include <solibre/file-chooser/navigation_keys.h>

#include <cstdint>

#include <solibre/toolkit/modifiers.h>

namespace solibre::filechooser {

namespace {

using toolkit::Modifier;

// The keysyms of xkb that move through folders.
constexpr std::uint32_t kLeft = 0xff51;
constexpr std::uint32_t kUp = 0xff52;
constexpr std::uint32_t kRight = 0xff53;
constexpr std::uint32_t kSmallG = 0x67;
constexpr std::uint32_t kCapitalG = 0x47;

}  // namespace

NavigationKey NavigationKeyOf(std::uint32_t keysym, toolkit::Modifiers held) {
  if (!held.Has(Modifier::kSuper) || held.Has(Modifier::kAlt) ||
      held.Has(Modifier::kCtrl)) {
    return NavigationKey::kNone;
  }
  // Super alone is the history's; Super with Shift is Go to Folder's. A plain
  // `g` is part of a name.
  if (!held.Has(Modifier::kShift)) {
    if (keysym == kLeft) {
      return NavigationKey::kBack;
    }
    if (keysym == kRight) {
      return NavigationKey::kForward;
    }
    return keysym == kUp ? NavigationKey::kEnclosing : NavigationKey::kNone;
  }
  const bool go_to = keysym == kSmallG || keysym == kCapitalG;
  return go_to ? NavigationKey::kGoTo : NavigationKey::kNone;
}

}  // namespace solibre::filechooser
