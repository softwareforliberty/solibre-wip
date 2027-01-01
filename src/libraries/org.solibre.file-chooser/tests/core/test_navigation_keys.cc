// Covers: files-app R15, R18, R41; file-libraries R6; adoption R4
//
// The keys that move through folders, by the toolkit's modifiers they carry.
#include <solibre/file-chooser/navigation_keys.h>

#include <cstdint>

#include <solibre/toolkit/modifiers.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The keysyms are xkb's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::filechooser::NavigationKey;
using solibre::filechooser::NavigationKeyOf;
using solibre::testing::Expect;
using solibre::toolkit::Modifier;
using solibre::toolkit::Modifiers;

constexpr std::uint32_t kLeft = 0xff51;
constexpr std::uint32_t kRight = 0xff53;
constexpr std::uint32_t kUp = 0xff52;
constexpr std::uint32_t kLetterG = 0x67;
constexpr std::uint32_t kCapitalG = 0x47;
constexpr std::uint32_t kLetterA = 0x61;

constexpr Modifiers kNone = Modifiers::None();
constexpr Modifiers kSuper = Modifiers::None().With(Modifier::kSuper);
constexpr Modifiers kSuperShift = kSuper.With(Modifier::kShift);
constexpr Modifiers kShift = Modifiers::None().With(Modifier::kShift);
constexpr Modifiers kSuperAndCtrl = kSuper.With(Modifier::kCtrl);
constexpr Modifiers kSuperAndAlt = kSuper.With(Modifier::kAlt);
constexpr Modifiers kAllFour =
    kSuperShift.With(Modifier::kAlt).With(Modifier::kCtrl);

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
  Expect(NavigationKeyOf(kRight, kSuperAndAlt) == NavigationKey::kNone);
  Expect(NavigationKeyOf(kCapitalG, kAllFour) == NavigationKey::kNone);
}

// Covers: files-whole-filesystem R7: Super+Up is the Enclosing Folder key
// under the modifier rule of the others.
void TestSuperUpIsEnclosingAndNoOtherUpIs() {
  Expect(NavigationKeyOf(kUp, kSuper) == NavigationKey::kEnclosing);
  Expect(NavigationKeyOf(kUp, kNone) == NavigationKey::kNone);
  Expect(NavigationKeyOf(kUp, kSuperShift) == NavigationKey::kNone);
  Expect(NavigationKeyOf(kUp, kSuperAndCtrl) == NavigationKey::kNone);
  Expect(NavigationKeyOf(kUp, kSuperAndAlt) == NavigationKey::kNone);
}

void TestAnyOtherKeyIsNoNavigationKey() {
  Expect(NavigationKeyOf(kLetterA, kSuperShift) == NavigationKey::kNone);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestSuperLeftIsBackAndSuperRightIsForward();
  TestSuperShiftGIsGoToFolderWhicheverCaseTheKeysymIs();
  TestAKeyWithOtherModifiersIsNoNavigationKey();
  TestSuperUpIsEnclosingAndNoOtherUpIs();
  TestAnyOtherKeyIsNoNavigationKey();
  return check_status();
}
