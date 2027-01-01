// Covers: files-app R4, R6, R15, R18, R24, R30, R41; toolkit-parts R5;
// file-libraries R6; files-whole-filesystem R7
//
// The command each key is, by the modifiers it carries, while no field takes
// it.
#include "core/keys.h"

#include <cstdint>

#include <solibre/toolkit/modifiers.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The keysyms are xkb's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::files::KeyCommand;
using solibre::files::KeyCommandOf;
using solibre::testing::Expect;
using solibre::toolkit::Modifier;
using solibre::toolkit::Modifiers;

constexpr std::uint32_t kBackSpace = 0xff08;
constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kEscape = 0xff1b;
constexpr std::uint32_t kF2 = 0xffbf;
constexpr std::uint32_t kHome = 0xff50;
constexpr std::uint32_t kLeft = 0xff51;
constexpr std::uint32_t kUp = 0xff52;
constexpr std::uint32_t kRight = 0xff53;
constexpr std::uint32_t kPageDown = 0xff56;
constexpr std::uint32_t kPeriod = 0x2e;
constexpr std::uint32_t kGreater = 0x3e;
constexpr std::uint32_t kLetterA = 0x61;

constexpr Modifiers kNone = Modifiers::None();
constexpr Modifiers kSuper = Modifiers::None().With(Modifier::kSuper);
constexpr Modifiers kShift = Modifiers::None().With(Modifier::kShift);
constexpr Modifiers kSuperShift = kSuper.With(Modifier::kShift);
constexpr Modifiers kAlt = Modifiers::None().With(Modifier::kAlt);
constexpr Modifiers kCtrl = Modifiers::None().With(Modifier::kCtrl);
constexpr Modifiers kAllFour =
    kSuperShift.With(Modifier::kAlt).With(Modifier::kCtrl);

KeyCommand Plain(std::uint32_t keysym) {
  return KeyCommandOf(keysym, kNone, false, false);
}

void TestF2AndEnterStartARename() {
  Expect(Plain(kF2) == KeyCommand::kRename);
  Expect(Plain(kReturn) == KeyCommand::kRename);
  Expect(KeyCommandOf(kReturn, kShift, false, false) == KeyCommand::kRename);
}

void TestEnterWithASuperHeldDoesNotRename() {
  Expect(KeyCommandOf(kReturn, kSuper, false, false) == KeyCommand::kNone);
  Expect(KeyCommandOf(kReturn, kCtrl, false, false) == KeyCommand::kNone);
  Expect(KeyCommandOf(kF2, kCtrl, false, false) == KeyCommand::kNone);
  Expect(KeyCommandOf(kF2, kAlt, false, false) == KeyCommand::kNone);
}

void TestEscapeClosesAFieldAndLeavesTheFilterToItsField() {
  Expect(KeyCommandOf(kEscape, kNone, true, false) == KeyCommand::kCloseField);
  Expect(KeyCommandOf(kEscape, kNone, false, true) == KeyCommand::kNone);
  Expect(KeyCommandOf(kEscape, kNone, true, true) == KeyCommand::kCloseField);
  Expect(Plain(kEscape) == KeyCommand::kNone);
}

void TestSuperBackSpaceMovesToTheTrash() {
  Expect(KeyCommandOf(kBackSpace, kSuper, false, false) ==
         KeyCommand::kMoveToTrash);
  Expect(Plain(kBackSpace) == KeyCommand::kNone);
  Expect(KeyCommandOf(kBackSpace, kSuperShift, false, false) ==
         KeyCommand::kNone);
}

void TestSuperShiftPeriodOrGreaterTogglesHiddenFiles() {
  Expect(KeyCommandOf(kPeriod, kSuperShift, false, false) ==
         KeyCommand::kToggleHidden);
  Expect(KeyCommandOf(kGreater, kSuperShift, false, false) ==
         KeyCommand::kToggleHidden);
  Expect(KeyCommandOf(kPeriod, kSuper, false, false) == KeyCommand::kNone);
  Expect(KeyCommandOf(kPeriod, kAllFour, false, false) == KeyCommand::kNone);
}

void TestSuperLeftAndRightGoBackAndForward() {
  Expect(KeyCommandOf(kLeft, kSuper, false, false) == KeyCommand::kBack);
  Expect(KeyCommandOf(kRight, kSuper, false, false) == KeyCommand::kForward);
  Expect(Plain(kLeft) == KeyCommand::kNone);
  Expect(KeyCommandOf(kLeft, kSuperShift, false, false) == KeyCommand::kNone);
}

// Covers: files-whole-filesystem R7
void TestSuperUpGoesToTheEnclosingFolder() {
  Expect(KeyCommandOf(kUp, kSuper, false, false) ==
         KeyCommand::kEnclosingFolder);
  Expect(Plain(kUp) == KeyCommand::kNone);
  Expect(KeyCommandOf(kUp, kSuperShift, false, false) == KeyCommand::kNone);
  Expect(KeyCommandOf(kUp, kSuper, true, false) == KeyCommand::kNone);
}

void TestTheListsKeysAreNoCommandOfFiles() {
  for (const std::uint32_t key : {kHome, kPageDown, kUp, kLetterA, kPeriod}) {
    Expect(Plain(key) == KeyCommand::kNone);
  }
}

void TestWhileAFieldIsOpenOrTheFilterHasTheFocusNoKeyIsFilesOwn() {
  for (const std::uint32_t key : {kF2, kReturn, kHome, kLetterA}) {
    Expect(KeyCommandOf(key, kNone, true, false) == KeyCommand::kNone);
    Expect(KeyCommandOf(key, kNone, false, true) == KeyCommand::kNone);
  }
  Expect(KeyCommandOf(kBackSpace, kSuper, true, false) == KeyCommand::kNone);
  Expect(KeyCommandOf(kLeft, kSuper, false, true) == KeyCommand::kNone);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestF2AndEnterStartARename();
  TestEnterWithASuperHeldDoesNotRename();
  TestEscapeClosesAFieldAndLeavesTheFilterToItsField();
  TestSuperBackSpaceMovesToTheTrash();
  TestSuperShiftPeriodOrGreaterTogglesHiddenFiles();
  TestSuperLeftAndRightGoBackAndForward();
  TestSuperUpGoesToTheEnclosingFolder();
  TestTheListsKeysAreNoCommandOfFiles();
  TestWhileAFieldIsOpenOrTheFilterHasTheFocusNoKeyIsFilesOwn();
  return check_status();
}
