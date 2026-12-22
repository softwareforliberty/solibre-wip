#include <solibre/file-chooser/navigation_keys.h>

#include <cstdint>

namespace solibre::filechooser {

namespace {

// The keysyms of xkb that move through folders.
constexpr std::uint32_t kLeft = 0xff51;
constexpr std::uint32_t kRight = 0xff53;
constexpr std::uint32_t kSmallG = 0x67;
constexpr std::uint32_t kCapitalG = 0x47;

}  // namespace

NavigationKey NavigationKeyOf(std::uint32_t keysym, HeldKeys held) {
  if (!held.super || held.alt_or_ctrl) {
    return NavigationKey::kNone;
  }
  // Super alone is the history's; Super with Shift is Go to Folder's. A plain
  // `g` is part of a name.
  if (!held.shift) {
    if (keysym == kLeft) {
      return NavigationKey::kBack;
    }
    return keysym == kRight ? NavigationKey::kForward : NavigationKey::kNone;
  }
  const bool go_to = keysym == kSmallG || keysym == kCapitalG;
  return go_to ? NavigationKey::kGoTo : NavigationKey::kNone;
}

}  // namespace solibre::filechooser
