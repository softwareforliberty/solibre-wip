// Covers: files-app R15, R18, R41; file-libraries R6
//
// The keys that move through folders, by the modifiers they carry.
#include <solibre/file-chooser/navigation_keys.h>

#include <cstdint>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The keysyms are xkb's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::filechooser::HeldKeys;
using solibre::filechooser::NavigationKey;
using solibre::filechooser::NavigationKeyOf;
using solibre::testing::Expect;

constexpr std::uint32_t kLeft = 0xff51;
constexpr std::uint32_t kRight = 0xff53;
constexpr std::uint32_t kUp = 0xff52;
constexpr std::uint32_t kLetterG = 0x67;
constexpr std::uint32_t kCapitalG = 0x47;
constexpr std::uint32_t kLetterA = 0x61;

constexpr HeldKeys kNone{};
constexpr HeldKeys kSuper{.super = true, .shift = false, .alt_or_ctrl = false};
constexpr HeldKeys kSuperShift{
    .super = true, .shift = true, .alt_or_ctrl = false};
constexpr HeldKeys kShift{.super = false, .shift = true, .alt_or_ctrl = false};
constexpr HeldKeys kSuperAndCtrl{
    .super = true, .shift = false, .alt_or_ctrl = true};
constexpr HeldKeys kAllThree{.super = true, .shift = true, .alt_or_ctrl = true};

void TestSuperLeftIsBackAndSuperRightIsForward() {
  Expect(NavigationKeyOf(kLeft, kSuper) == NavigationKey::kBack);
  Expect(NavigationKeyOf(kRight, kSuper) == NavigationKey::kForward);
}

void TestSuperShiftGIsGoToFolderWhicheverCaseTheKeysymIs() {
  Expect(NavigationKeyOf(kCapitalG, kSuperShift) == NavigationKey::kGoTo);
  Expect(NavigationKeyOf(kLetterG, kSuperShift) == NavigationKey::kGoTo);
}

void TestAKeyWithOtherModifiersIsNoNavigationKey() {
  Expect(NavigationKeyOf(kLeft, kNone) == NavigationKey::kNone);
  Expect(NavigationKeyOf(kRight, kShift) == NavigationKey::kNone);
  Expect(NavigationKeyOf(kLeft, kSuperShift) == NavigationKey::kNone);
  Expect(NavigationKeyOf(kLetterG, kSuper) == NavigationKey::kNone);
  Expect(NavigationKeyOf(kLetterG, kNone) == NavigationKey::kNone);
  Expect(NavigationKeyOf(kLeft, kSuperAndCtrl) == NavigationKey::kNone);
  Expect(NavigationKeyOf(kCapitalG, kAllThree) == NavigationKey::kNone);
}

void TestAnyOtherKeyIsNoNavigationKey() {
  Expect(NavigationKeyOf(kUp, kSuper) == NavigationKey::kNone);
  Expect(NavigationKeyOf(kLetterA, kSuperShift) == NavigationKey::kNone);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestSuperLeftIsBackAndSuperRightIsForward();
  TestSuperShiftGIsGoToFolderWhicheverCaseTheKeysymIs();
  TestAKeyWithOtherModifiersIsNoNavigationKey();
  TestAnyOtherKeyIsNoNavigationKey();
  return check_status();
}
