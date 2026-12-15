// Covers: files-app R4, R6, R15, R16, R17, R18, R24, R30, R41
//
// The modifier keys Files tracks itself, and the command each key is while no
// field takes it.
#include "core/keys.h"

#include <cstdint>
#include <initializer_list>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "browse/core/list_keys.h"

// The keysyms are xkb's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::files::KeyCommand;
using solibre::files::KeyCommandOf;
using solibre::files::ModifierKeys;
using solibre::testing::Expect;

constexpr std::uint32_t kShiftL = 0xffe1;
constexpr std::uint32_t kShiftR = 0xffe2;
constexpr std::uint32_t kControlL = 0xffe3;
constexpr std::uint32_t kAltL = 0xffe9;
constexpr std::uint32_t kSuperL = 0xffeb;
constexpr std::uint32_t kSuperR = 0xffec;
constexpr std::uint32_t kBackSpace = 0xff08;
constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kEscape = 0xff1b;
constexpr std::uint32_t kF2 = 0xffbf;
// jscpd:ignore-start (the test restates the keys it presses)
constexpr std::uint32_t kHome = 0xff50;
constexpr std::uint32_t kLeft = 0xff51;
constexpr std::uint32_t kUp = 0xff52;
constexpr std::uint32_t kRight = 0xff53;
constexpr std::uint32_t kPageUp = 0xff55;
constexpr std::uint32_t kPageDown = 0xff56;
constexpr std::uint32_t kEnd = 0xff57;
constexpr std::uint32_t kPeriod = 0x2e;
constexpr std::uint32_t kGreater = 0x3e;
// jscpd:ignore-end
constexpr std::uint32_t kLetterA = 0x61;

ModifierKeys Holding(std::initializer_list<std::uint32_t> keys) {
  ModifierKeys held;
  for (const std::uint32_t key : keys) {
    held.Press(key);
  }
  return held;
}

KeyCommand Plain(std::uint32_t keysym, std::string_view text = "") {
  return KeyCommandOf(keysym, text, ModifierKeys(), false, false);
}

void TestNoModifierIsHeldAtFirst() {
  const ModifierKeys held;

  Expect(!held.Super());
  Expect(!held.Shift());
  Expect(!held.Alt());
  Expect(!held.Ctrl());
}

void TestAPressHoldsAModifierAndItsReleaseLetsGo() {
  ModifierKeys held;

  held.Press(kSuperL);
  Expect(held.Super());
  held.Release(kSuperL);
  Expect(!held.Super());
  held.Press(kShiftL);
  held.Press(kControlL);
  held.Press(kAltL);
  Expect(held.Shift());
  Expect(held.Ctrl());
  Expect(held.Alt());
}

void TestAModifierWithTwoKeysIsHeldUntilBothAreReleased() {
  ModifierKeys held;
  held.Press(kShiftL);
  held.Press(kShiftR);

  held.Release(kShiftL);
  Expect(held.Shift());
  held.Release(kShiftR);
  Expect(!held.Shift());
}

void TestAReleaseThatWasNeverPressedHoldsNothingBack() {
  ModifierKeys held;
  held.Release(kSuperL);
  held.Press(kSuperL);
  Expect(held.Super());
  held.Release(kSuperL);
  Expect(!held.Super());
}

void TestOtherKeysAreNotModifiers() {
  ModifierKeys held;
  held.Press(kLetterA);
  held.Release(kLetterA);

  Expect(!held.Super());
  Expect(!held.Shift());
}

void TestForgettingReleasesEveryModifier() {
  ModifierKeys held = Holding({kSuperL, kShiftL, kAltL, kControlL});

  held.Forget();

  Expect(!held.Super());
  Expect(!held.Shift());
  Expect(!held.Alt());
  Expect(!held.Ctrl());
}

void TestF2AndEnterStartARename() {
  Expect(Plain(kF2) == KeyCommand::kRename);
  Expect(Plain(kReturn, "\r") == KeyCommand::kRename);
}

void TestEnterWithASuperHeldDoesNotRename() {
  Expect(KeyCommandOf(kReturn, "\r", Holding({kSuperL}), false, false) ==
         KeyCommand::kNone);
}

void TestEscapeClosesAFieldOrClearsTheFilterThatHasTheFocus() {
  Expect(KeyCommandOf(kEscape, "", ModifierKeys(), true, false) ==
         KeyCommand::kCloseField);
  Expect(KeyCommandOf(kEscape, "", ModifierKeys(), false, true) ==
         KeyCommand::kClearFilter);
  Expect(KeyCommandOf(kEscape, "", ModifierKeys(), true, true) ==
         KeyCommand::kCloseField);
  Expect(Plain(kEscape) == KeyCommand::kNone);
}

void TestSuperBackSpaceMovesToTheTrash() {
  Expect(KeyCommandOf(kBackSpace, "\b", Holding({kSuperL}), false, false) ==
         KeyCommand::kMoveToTrash);
  Expect(KeyCommandOf(kBackSpace, "\b", Holding({kSuperR}), false, false) ==
         KeyCommand::kMoveToTrash);
  Expect(Plain(kBackSpace, "\b") == KeyCommand::kNone);
  Expect(KeyCommandOf(kBackSpace, "\b", Holding({kSuperL, kShiftL}), false,
                      false) == KeyCommand::kNone);
}

void TestSuperShiftPeriodOrGreaterTogglesHiddenFiles() {
  const ModifierKeys both = Holding({kSuperL, kShiftL});

  Expect(KeyCommandOf(kPeriod, ".", both, false, false) ==
         KeyCommand::kToggleHidden);
  Expect(KeyCommandOf(kGreater, ">", both, false, false) ==
         KeyCommand::kToggleHidden);
  Expect(KeyCommandOf(kPeriod, ".", Holding({kSuperL}), false, false) ==
         KeyCommand::kNone);
  Expect(KeyCommandOf(kPeriod, ".", Holding({kSuperL, kShiftL, kAltL}), false,
                      false) == KeyCommand::kNone);
}

void TestSuperLeftAndRightGoBackAndForward() {
  const ModifierKeys super = Holding({kSuperL});

  Expect(KeyCommandOf(kLeft, "", super, false, false) == KeyCommand::kBack);
  Expect(KeyCommandOf(kRight, "", super, false, false) == KeyCommand::kForward);
  Expect(Plain(kLeft) == KeyCommand::kNone);
  Expect(KeyCommandOf(kLeft, "", Holding({kSuperL, kShiftL}), false, false) ==
         KeyCommand::kNone);
}

void TestHomeEndAndThePagesSelect() {
  Expect(Plain(kHome) == KeyCommand::kFirst);
  Expect(Plain(kEnd) == KeyCommand::kLast);
  Expect(Plain(kPageUp) == KeyCommand::kPageUp);
  Expect(Plain(kPageDown) == KeyCommand::kPageDown);
  Expect(KeyCommandOf(kHome, "", Holding({kSuperL}), false, false) ==
         KeyCommand::kNone);
}

void TestUpAndDownAreTheViewsOwn() { Expect(Plain(kUp) == KeyCommand::kNone); }

void TestATextPressIsTypeAheadUnlessSuperAltOrCtrlIsHeld() {
  Expect(Plain(kLetterA, "a") == KeyCommand::kTypeAhead);
  Expect(KeyCommandOf(kLetterA, "A", Holding({kShiftL}), false, false) ==
         KeyCommand::kTypeAhead);
  Expect(KeyCommandOf(kLetterA, "a", Holding({kSuperL}), false, false) ==
         KeyCommand::kNone);
  Expect(KeyCommandOf(kLetterA, "a", Holding({kAltL}), false, false) ==
         KeyCommand::kNone);
  Expect(KeyCommandOf(kLetterA, "a", Holding({kControlL}), false, false) ==
         KeyCommand::kNone);
}

void TestAPeriodWithoutSuperAndShiftIsTypeAhead() {
  Expect(Plain(kPeriod, ".") == KeyCommand::kTypeAhead);
  Expect(Plain(kGreater, ">") == KeyCommand::kTypeAhead);
  Expect(KeyCommandOf(kPeriod, ".", Holding({kSuperL}), false, false) ==
         KeyCommand::kNone);
}

void TestAPressWithNoTextOrOnlyControlTextIsNotTypeAhead() {
  Expect(Plain(kLetterA, "") == KeyCommand::kNone);
  Expect(Plain(kLetterA, "\t") == KeyCommand::kNone);
  Expect(Plain(kLetterA, "\x7f") == KeyCommand::kNone);
  Expect(Plain(kLetterA, "é") == KeyCommand::kTypeAhead);
}

void TestWhileAFieldIsOpenOrTheFilterHasTheFocusNoKeyIsFilesOwn() {
  for (const std::uint32_t key :
       {kF2, kReturn, kHome, kEnd, kPageUp, kPageDown, kLetterA}) {
    Expect(KeyCommandOf(key, "a", ModifierKeys(), true, false) ==
           KeyCommand::kNone);
    Expect(KeyCommandOf(key, "a", ModifierKeys(), false, true) ==
           KeyCommand::kNone);
  }
  const ModifierKeys super = Holding({kSuperL});
  Expect(KeyCommandOf(kBackSpace, "\b", super, true, false) ==
         KeyCommand::kNone);
  Expect(KeyCommandOf(kLeft, "", super, false, true) == KeyCommand::kNone);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestNoModifierIsHeldAtFirst();
  TestAPressHoldsAModifierAndItsReleaseLetsGo();
  TestAModifierWithTwoKeysIsHeldUntilBothAreReleased();
  TestAReleaseThatWasNeverPressedHoldsNothingBack();
  TestOtherKeysAreNotModifiers();
  TestForgettingReleasesEveryModifier();
  TestF2AndEnterStartARename();
  TestEnterWithASuperHeldDoesNotRename();
  TestEscapeClosesAFieldOrClearsTheFilterThatHasTheFocus();
  TestSuperBackSpaceMovesToTheTrash();
  TestSuperShiftPeriodOrGreaterTogglesHiddenFiles();
  TestSuperLeftAndRightGoBackAndForward();
  TestHomeEndAndThePagesSelect();
  TestUpAndDownAreTheViewsOwn();
  TestATextPressIsTypeAheadUnlessSuperAltOrCtrlIsHeld();
  TestAPeriodWithoutSuperAndShiftIsTypeAhead();
  TestAPressWithNoTextOrOnlyControlTextIsNotTypeAhead();
  TestWhileAFieldIsOpenOrTheFilterHasTheFocusNoKeyIsFilesOwn();
  return check_status();
}
