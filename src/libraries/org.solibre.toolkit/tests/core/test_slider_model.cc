// Covers: canvas-slider R12, R13, R14, R15, R16, R18
// Covers: slider-follow-ups R1, R2, R5, R30, R31, R32, R33, R34
//
// The rules of a slider's value: its range and step, its tick marks and the
// lock to them, and what the app's calls and the user's input make of the
// value.
#include "core/slider_model.h"

#include <cmath>
#include <cstdint>
#include <expected>
#include <limits>
#include <optional>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/mark_values.h"
#include "scene/keysyms.h"
#include "solibre/toolkit/error.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,bugprone-unchecked-optional-access)
namespace {

namespace keysym = solibre::display::keysym;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::MarkForm;
using solibre::toolkit::detail::MarkInterval;
using solibre::toolkit::detail::MarkList;
using solibre::toolkit::detail::SliderAxis;
using solibre::toolkit::detail::SliderModel;

constexpr double kInfinity = std::numeric_limits<double>::infinity();
constexpr double kNotANumber = std::numeric_limits<double>::quiet_NaN();

// A slider at `value` of 0 to 100.
SliderModel Percent(double value) { return *SliderModel::Make(0, 100, value); }

void TestASliderHoldsTheValueItIsMadeWith() {
  Expect(Percent(40).Value() == 40);
}

// Whether `result` is refused with `kOutOfRange`.
template <typename T>
bool Refused(const std::expected<T, Error> &result) {
  return !result && result.error() == Error::kOutOfRange;
}

void TestANumberThatIsNotFiniteMakesNoSlider() {
  Expect(Refused(SliderModel::Make(-kInfinity, 100, 40)));
  Expect(Refused(SliderModel::Make(0, kInfinity, 40)));
  Expect(Refused(SliderModel::Make(0, 100, kNotANumber)));
  Expect(Refused(SliderModel::Make(kNotANumber, 100, 40)));
}

void TestAMinimumThatIsNotBelowTheMaximumMakesNoSlider() {
  Expect(Refused(SliderModel::Make(50, 50, 50)));
  Expect(Refused(SliderModel::Make(100, 0, 40)));
}

void TestAValueOutsideTheRangeMakesNoSlider() {
  Expect(Refused(SliderModel::Make(0, 100, -1)));
  Expect(Refused(SliderModel::Make(0, 100, 101)));
}

void TestTheAppSetsTheValue() {
  SliderModel slider = Percent(40);
  Expect(slider.SetValue(75).has_value());
  Expect(slider.Value() == 75);
}

void TestAValueOutsideTheRangeIsRefusedAndChangesNothing() {
  SliderModel slider = Percent(40);
  Expect(Refused(slider.SetValue(-1)));
  Expect(Refused(slider.SetValue(101)));
  Expect(Refused(slider.SetValue(kNotANumber)));
  Expect(Refused(slider.SetValue(kInfinity)));
  Expect(slider.Value() == 40);
}

// A slider at `value` of 0 to 100 with `step`.
SliderModel Stepped(double step, double value) {
  SliderModel slider = Percent(value);
  Expect(slider.SetStep(step).has_value());
  return slider;
}

void TestAStepMovesTheValueToTheNearestAllowedOne() {
  Expect(Stepped(25, 40).Value() == 50);
  Expect(Stepped(25, 30).Value() == 25);
}

// A slider at `value` of 0 to 10 with a step of 4: 0, 4, 8 and 10 are allowed.
SliderModel ShortLastStep(double value) {
  SliderModel slider = *SliderModel::Make(0, 10, value);
  Expect(slider.SetStep(4).has_value());
  return slider;
}

void TestTheHigherOfTwoValuesEquallyCloseWins() {
  Expect(ShortLastStep(6).Value() == 8);
  Expect(ShortLastStep(2).Value() == 4);
}

void TestTheMaximumIsAllowedThoughNoStepEndsThere() {
  Expect(ShortLastStep(10).Value() == 10);
  Expect(ShortLastStep(9.5).Value() == 10);
  Expect(ShortLastStep(9).Value() == 10);
  Expect(ShortLastStep(8.9).Value() == 8);
}

void TestAStepOutsideItsRangeIsRefusedAndChangesNothing() {
  SliderModel slider = Stepped(25, 50);
  Expect(Refused(slider.SetStep(0)));
  Expect(Refused(slider.SetStep(-5)));
  Expect(Refused(slider.SetStep(101)));
  Expect(Refused(slider.SetStep(kInfinity)));
  Expect(Refused(slider.SetStep(kNotANumber)));
  // The smallest double has no half, which the steps are counted in.
  Expect(Refused(slider.SetStep(std::numeric_limits<double>::denorm_min())));
  // The step of 25 stays.
  Expect(slider.SetValue(30).has_value());
  Expect(slider.Value() == 25);
}

void TestAStepAsWideAsTheRangeIsTaken() {
  Expect(Stepped(100, 60).Value() == 100);
}

void TestWithNoStepEveryNumberInTheRangeIsAllowed() {
  SliderModel slider = Stepped(25, 50);
  Expect(slider.SetStep(std::nullopt).has_value());
  Expect(slider.SetValue(30).has_value());
  Expect(slider.Value() == 30);
}

void TestAValueTheAppSetsMovesToAnAllowedOne() {
  SliderModel slider = Stepped(25, 50);
  Expect(slider.SetValue(40).has_value());
  Expect(slider.Value() == 50);
}

void TestAValueOutsideANewRangeMovesIntoIt() {
  SliderModel slider = Percent(40);
  Expect(slider.SetRange(50, 100).has_value());
  Expect(slider.Value() == 50);
}

void TestARangeThatCannotHoldIsRefusedAndChangesNothing() {
  SliderModel slider = Stepped(25, 50);
  Expect(Refused(slider.SetRange(50, 50)));
  Expect(Refused(slider.SetRange(80, 20)));
  Expect(Refused(slider.SetRange(-kInfinity, 100)));
  Expect(Refused(slider.SetRange(0, kInfinity)));
  Expect(Refused(slider.SetRange(kNotANumber, 100)));
  Expect(Refused(slider.SetRange(0, 24)));
  // The range of 0 to 100 stays.
  Expect(slider.SetValue(100).has_value());
  Expect(slider.Value() == 100);
  Expect(slider.SetRange(0, 25).has_value());
}

// The slider draws the knob at this share of its track.
void TestTheShareIsTheValuesPlaceInTheRange() {
  Expect(Percent(0).Share() == 0);
  Expect(Percent(25).Share() == 0.25);
  Expect(Percent(100).Share() == 1);
  Expect(SliderModel::Make(50, 150, 100)->Share() == 0.5);
}

void TestARangeWiderThanADoubleStillHasAShare() {
  constexpr double kHuge = std::numeric_limits<double>::max();
  Expect(SliderModel::Make(-kHuge, kHuge, 0)->Share() == 0.5);
}

// A slider this long has a track of 100 units under a knob of 16, so on one
// of 0 to 100 the knob's center is at the value plus 8.
constexpr double kLength = 116;

void TestAPressOffTheKnobMovesTheKnobThere() {
  SliderModel slider = Percent(40);
  Expect(slider.Press(83, kLength, 0));
  Expect(slider.Value() == 75);
}

void TestAPressOnTheKnobKeepsThePointPressedUnderThePointer() {
  SliderModel slider = Percent(40);
  // The knob's center is at 48: this is 5 units right of it.
  Expect(!slider.Press(53, kLength, 0));
  Expect(slider.Value() == 40);
  Expect(slider.Drag(73, kLength));
  Expect(slider.Value() == 60);
}

// The knob is round and 16 units across, so a press level with it but above
// or below it, or past its rim at a corner, moves it.
void TestAPressBesideTheKnobMovesTheKnobThere() {
  for (const SliderAxis axis :
       {SliderAxis::kHorizontal, SliderAxis::kVertical}) {
    const bool vertical = axis == SliderAxis::kVertical;
    // The knob's center is at 48 from the minimum's end.
    const double beside = vertical ? kLength - 53 : 53;
    for (const double off_center : {-10.0, 10.0, 7.0}) {
      SliderModel slider = *SliderModel::Make(0, 100, 40, axis);
      Expect(slider.Press(beside, kLength, off_center));
      Expect(slider.Value() == 45);
    }
    SliderModel within = *SliderModel::Make(0, 100, 40, axis);
    Expect(!within.Press(beside, kLength, 6));
    Expect(within.Value() == 40);
  }
}

void TestTheValueStaysAtAnEndWhileThePointerIsPastIt() {
  SliderModel slider = Percent(40);
  Expect(!slider.Press(48, kLength, 0));
  Expect(slider.Drag(-500, kLength));
  Expect(slider.Value() == 0);
  Expect(slider.Drag(500, kLength));
  Expect(slider.Value() == 100);
}

void TestAVerticalSlidersMinimumIsAtItsBottom() {
  SliderModel slider = *SliderModel::Make(0, 100, 40, SliderAxis::kVertical);
  // The knob's center is 68 units from the top: this is off the knob.
  Expect(slider.Press(33, kLength, 0));
  Expect(slider.Value() == 75);
  Expect(slider.Drag(500, kLength));
  Expect(slider.Value() == 0);
}

void TestAPressOnAVerticalKnobKeepsThePointPressed() {
  SliderModel slider = *SliderModel::Make(0, 100, 40, SliderAxis::kVertical);
  Expect(!slider.Press(70, kLength, 0));
  Expect(slider.Drag(50, kLength));
  Expect(slider.Value() == 60);
}

void TestASliderNoLongerThanItsKnobIsNotMovedByThePointer() {
  for (const double length : {16.0, 10.0}) {
    for (const double place : {-20.0, 3.0, 8.0, 40.0}) {
      SliderModel slider = Percent(40);
      Expect(!slider.Press(place, length, 0));
      Expect(!slider.Drag(place + 30, length));
      Expect(slider.Value() == 40);
    }
  }
}

void TestAReleasesPlaceCountsAsALastDragAndEndsThePress() {
  SliderModel slider = Percent(40);
  Expect(!slider.Press(48, kLength, 0));
  Expect(slider.Release(68, kLength));
  Expect(slider.Value() == 60);
  Expect(!slider.Drag(90, kLength));
  Expect(slider.Value() == 60);
}

void TestADragOrReleaseWithNoPressDoesNothing() {
  SliderModel slider = Percent(40);
  Expect(!slider.Drag(90, kLength));
  Expect(!slider.Release(90, kLength));
  Expect(slider.Value() == 40);
}

// Working a value out from a place can round it: here the knob's center gives
// 57.10000000000001 back.
void TestAReturnToThePressedPlaceGivesExactlyTheOldValue() {
  SliderModel slider = Percent(57.1);
  Expect(!slider.Press(65.6, kLength, 0));
  Expect(slider.Drag(80, kLength));
  Expect(slider.Drag(65.6, kLength));
  Expect(slider.Value() == 57.1);
  Expect(!slider.Release(65.6, kLength));
  Expect(slider.Value() == 57.1);
}

void TestACancelEndsThePressAndKeepsTheValue() {
  SliderModel slider = Percent(40);
  Expect(!slider.Press(48, kLength, 0));
  Expect(slider.Drag(68, kLength));
  slider.Cancel();
  Expect(!slider.Drag(90, kLength));
  Expect(!slider.Release(90, kLength));
  Expect(slider.Value() == 60);
}

// A slider at 40 with its knob pressed, so the value at place 48 is kept.
SliderModel Pressed() {
  SliderModel slider = Percent(40);
  Expect(!slider.Press(48, kLength, 0));
  return slider;
}

void TestANewRuleInMidDragIsKeptAtThePlacePressed() {
  SliderModel stepped = Pressed();
  Expect(stepped.SetStep(25).has_value());
  Expect(!stepped.Release(48, kLength));
  Expect(stepped.Value() == 50);
  SliderModel widened = Pressed();
  Expect(widened.SetRange(0, 200).has_value());
  Expect(widened.Release(48, kLength));
  Expect(widened.Value() == 80);
  SliderModel set = Pressed();
  Expect(set.SetValue(90).has_value());
  Expect(set.Release(48, kLength));
  Expect(set.Value() == 40);
}

void TestAnArrowMovesByTheStep() {
  SliderModel slider = Stepped(25, 50);
  Expect(slider.Key(keysym::kRight) == true);
  Expect(slider.Value() == 75);
  Expect(slider.Key(keysym::kLeft) == true);
  Expect(slider.Value() == 50);
  Expect(slider.Key(keysym::kUp) == true);
  Expect(slider.Value() == 75);
  Expect(slider.Key(keysym::kDown) == true);
  Expect(slider.Value() == 50);
}

void TestWithNoStepAnArrowMovesByAHundredthOfTheRange() {
  SliderModel slider = *SliderModel::Make(0, 200, 50);
  Expect(slider.Key(keysym::kRight) == true);
  Expect(slider.Value() == 52);
  Expect(slider.Key(keysym::kDown) == true);
  Expect(slider.Value() == 50);
}

void TestAPageKeyMovesByATenthOfTheRange() {
  SliderModel slider = *SliderModel::Make(0, 200, 50);
  Expect(slider.Key(keysym::kPageUp) == true);
  Expect(slider.Value() == 70);
  Expect(slider.Key(keysym::kPageDown) == true);
  Expect(slider.Value() == 50);
}

void TestAPageKeyMovesByTheStepWhenThatIsMore() {
  SliderModel slider = Stepped(25, 50);
  Expect(slider.Key(keysym::kPageUp) == true);
  Expect(slider.Value() == 75);
}

// A range wider than the largest double, whose width overflows.
SliderModel Widest(double value) {
  return *SliderModel::Make(-1e308, 1e308, value);
}

void TestKeysStepThroughARangeWiderThanADouble() {
  SliderModel slider = Widest(0);
  Expect(slider.Key(keysym::kRight) == true);
  Expect(slider.Value() == 2e306);
  SliderModel paged = Widest(0);
  Expect(paged.Key(keysym::kPageUp) == true);
  Expect(paged.Value() == 2e307);
}

void TestAStepHoldsInARangeWiderThanADouble() {
  SliderModel slider = Widest(0);
  Expect(slider.SetStep(1e307).has_value());
  Expect(slider.SetValue(9e307).has_value());
  Expect(std::abs(slider.Value() - 9e307) < 1e293);
}

// Steps far finer than a double tells apart, so their count overflows.
void TestAStepTooFineToCountKeepsTheValue() {
  SliderModel slider = *SliderModel::Make(0, 1, 0.5);
  Expect(slider.SetStep(1e-320).has_value());
  Expect(slider.Value() == 0.5);
}

void TestHomeAndEndSetTheEnds() {
  SliderModel slider = Stepped(25, 50);
  Expect(slider.Key(keysym::kEnd) == true);
  Expect(slider.Value() == 100);
  Expect(slider.Key(keysym::kHome) == true);
  Expect(slider.Value() == 0);
}

void TestAnyOtherKeyIsNotTheSliders() {
  SliderModel slider = Percent(40);
  Expect(!slider.Key(keysym::kTab).has_value());
  Expect(!slider.Key(keysym::kReturn).has_value());
  Expect(!slider.Key(keysym::kSpace).has_value());
  Expect(slider.Value() == 40);
}

void TestAKeyAtAnEndIsTheSlidersThoughNothingChanges() {
  SliderModel top = Percent(100);
  Expect(top.Key(keysym::kRight) == false);
  Expect(top.Key(keysym::kPageUp) == false);
  Expect(top.Key(keysym::kEnd) == false);
  SliderModel bottom = Percent(0);
  Expect(bottom.Key(keysym::kDown) == false);
  Expect(bottom.Key(keysym::kPageDown) == false);
  Expect(bottom.Key(keysym::kHome) == false);
  Expect(top.Value() == 100);
  Expect(bottom.Value() == 0);
}

// Marks every `interval`.
MarkForm Every(double interval) { return MarkInterval{interval}; }

// A slider at `value` of 0 to 100 with marks of `form`, locked to them.
SliderModel Locked(const MarkForm &form, double value) {
  SliderModel slider = Percent(value);
  Expect(slider.SetMarks(form).has_value());
  slider.SetLocked(true);
  return slider;
}

// Covers: slider-follow-ups R1, R32
void TestTheMarksAreOffUntilSetAndOffAgainOnceRemoved() {
  SliderModel slider = Percent(40);
  Expect(!slider.Marks());
  Expect(slider.SetMarks(Every(25)).has_value());
  Expect(slider.Marks() && slider.Marks()->Above(0) == 25);
  Expect(slider.SetMarks(std::nullopt).has_value());
  Expect(!slider.Marks());
  Expect(slider.SetMarks(Every(25)).has_value());
  Expect(slider.SetMarks(MarkList{}).has_value());
  Expect(!slider.Marks());
}

// Covers: slider-follow-ups R2
void TestARefusedFormChangesNothing() {
  SliderModel slider = Locked(Every(25), 50);
  Expect(Refused(slider.SetMarks(Every(0))));
  Expect(Refused(slider.SetMarks(MarkList{{101}})));
  Expect(slider.Marks() && slider.Marks()->Above(0) == 25);
  Expect(slider.Value() == 50);
}

// Covers: slider-follow-ups R5
void TestMarksAloneChangeNothingTheStepAllows() {
  SliderModel slider = Stepped(5, 40);
  Expect(slider.SetMarks(Every(25)).has_value());
  Expect(slider.Value() == 40);
  Expect(slider.SetValue(32).has_value());
  Expect(slider.Value() == 30);
  Expect(slider.Key(keysym::kRight) == true);
  Expect(slider.Value() == 35);
}

// Covers: slider-follow-ups R31, R33
void TestLockingMovesTheValueToAMarkAndUnlockingLeavesIt() {
  SliderModel slider = Stepped(5, 40);
  Expect(slider.SetMarks(Every(25)).has_value());
  slider.SetLocked(true);
  Expect(slider.Value() == 50);
  Expect(slider.SetValue(30).has_value());
  Expect(slider.Value() == 25);
  Expect(Refused(slider.SetValue(101)));
  slider.SetLocked(false);
  Expect(slider.Value() == 25);
}

// Covers: slider-follow-ups R33
void TestEachNewSetOfAllowedValuesMovesTheValueToTheNearest() {
  SliderModel formed = Locked(Every(25), 50);
  Expect(formed.SetMarks(Every(30)).has_value());
  Expect(formed.Value() == 60);
  Expect(formed.SetRange(0, 50).has_value());
  Expect(formed.Value() == 50);
  Expect(formed.SetRange(0, 200).has_value());
  Expect(formed.Value() == 60);
  // Removing the marks brings the step back.
  SliderModel removed = Stepped(8, 40);
  removed.SetLocked(true);
  Expect(removed.SetMarks(Every(25)).has_value());
  Expect(removed.Value() == 50);
  Expect(removed.SetMarks(std::nullopt).has_value());
  Expect(removed.Value() == 48);
}

// Covers: slider-follow-ups R31
void TestTheStepIsKeptButDecidesNothingWhileLocked() {
  SliderModel slider = Locked(Every(25), 50);
  Expect(slider.SetStep(40).has_value());
  Expect(slider.Value() == 50);
  Expect(Refused(slider.SetStep(101)));
  Expect(Refused(slider.SetRange(0, 30)));
  slider.SetLocked(false);
  Expect(slider.Value() == 40);
}

// Covers: slider-follow-ups R31
void TestALockWithNoMarkValuesDoesNothing() {
  SliderModel early = Stepped(5, 40);
  early.SetLocked(true);
  Expect(early.SetValue(32).has_value());
  Expect(early.Value() == 30);
  Expect(early.Key(keysym::kRight) == true);
  Expect(early.Value() == 35);
  Expect(early.SetMarks(Every(25)).has_value());
  Expect(early.Value() == 25);
  // A list that the range leaves out has no mark values either (R30).
  SliderModel out = Locked(MarkList{{10, 90}}, 40);
  Expect(out.SetRange(20, 80).has_value());
  Expect(out.Value() == 20);
  Expect(out.SetValue(33).has_value());
  Expect(out.Value() == 33);
  Expect(out.SetRange(0, 100).has_value());
  Expect(out.Value() == 10);
}

// The value that `keysym` gives a slider at `value` locked to marks of
// `form`, and that it takes the key, saying whether that changed it.
double AfterKey(const MarkForm &form, double value, std::uint32_t keysym) {
  SliderModel slider = Locked(form, value);
  const std::optional<bool> changed = slider.Key(keysym);
  Expect(changed == (slider.Value() != value));
  return slider.Value();
}

// Covers: slider-follow-ups R34
void TestKeysOnALockedSliderGoFromMarkToMarkOfAList() {
  const MarkForm list = MarkList{{0, 10, 50, 100}};
  Expect(AfterKey(list, 10, keysym::kRight) == 50);
  Expect(AfterKey(list, 10, keysym::kUp) == 50);
  Expect(AfterKey(list, 10, keysym::kPageUp) == 50);
  Expect(AfterKey(list, 10, keysym::kLeft) == 0);
  Expect(AfterKey(list, 10, keysym::kDown) == 0);
  Expect(AfterKey(list, 10, keysym::kPageDown) == 0);
  Expect(AfterKey(list, 100, keysym::kPageDown) == 50);
  // Home and End go to the lowest and highest, not the minimum and maximum.
  const MarkForm inner = MarkList{{20, 60}};
  Expect(AfterKey(inner, 60, keysym::kHome) == 20);
  Expect(AfterKey(inner, 20, keysym::kEnd) == 60);
  // At an end, a key past it is the slider's and changes nothing.
  Expect(AfterKey(inner, 20, keysym::kLeft) == 20);
  Expect(AfterKey(inner, 20, keysym::kPageDown) == 20);
  Expect(AfterKey(inner, 60, keysym::kRight) == 60);
  Expect(AfterKey(inner, 60, keysym::kPageUp) == 60);
  Expect(!Locked(inner, 20).Key('a'));
}

// Covers: slider-follow-ups R34
void TestKeysOnALockedSliderGoFromMarkToMarkOfAnInterval() {
  Expect(AfterKey(Every(30), 60, keysym::kRight) == 90);
  Expect(AfterKey(Every(30), 90, keysym::kRight) == 100);
  Expect(AfterKey(Every(30), 100, keysym::kLeft) == 90);
  // A tenth of the range from 60 is nearest to 60 itself, so the next one.
  Expect(AfterKey(Every(30), 60, keysym::kPageUp) == 90);
  Expect(AfterKey(Every(30), 60, keysym::kPageDown) == 30);
  // With marks closer than that, the one nearest to a tenth away.
  Expect(AfterKey(Every(4), 40, keysym::kPageUp) == 52);
  Expect(AfterKey(Every(4), 40, keysym::kPageDown) == 32);
  Expect(AfterKey(Every(30), 60, keysym::kHome) == 0);
  Expect(AfterKey(Every(30), 60, keysym::kEnd) == 100);
  Expect(AfterKey(Every(30), 0, keysym::kPageDown) == 0);
  Expect(AfterKey(Every(30), 100, keysym::kPageUp) == 100);
}

// Covers: slider-follow-ups R34
void TestAPressAndADragOnALockedSliderJumpFromMarkToMark() {
  SliderModel slider = Locked(MarkList{{10, 50, 90}}, 10);
  Expect(slider.Press(68, kLength, 0));
  Expect(slider.Value() == 50);
  Expect(!slider.Drag(70, kLength));
  Expect(slider.Drag(90, kLength));
  Expect(slider.Value() == 90);
  // Past an end the knob stays at the lowest or highest.
  Expect(!slider.Drag(200, kLength));
  Expect(slider.Drag(-100, kLength));
  Expect(slider.Value() == 10);
}

// Covers: slider-follow-ups R4, R33
void TestMarksSetInMidDragChangeAFreeKnobsDragNothing() {
  SliderModel free = Pressed();
  Expect(free.SetMarks(Every(25)).has_value());
  Expect(free.Drag(68, kLength));
  Expect(free.Value() == 60);
  Expect(free.Release(48, kLength));
  Expect(free.Value() == 40);
  // A locked knob's drag goes on from the new marks, with its grab.
  SliderModel locked = Pressed();
  locked.SetLocked(true);
  Expect(locked.SetMarks(Every(25)).has_value());
  Expect(!locked.Release(48, kLength));
  Expect(locked.Value() == 50);
  SliderModel unlocked = Locked(Every(25), 50);
  Expect(!unlocked.Press(58, kLength, 0));
  unlocked.SetLocked(false);
  Expect(unlocked.Drag(70, kLength));
  Expect(unlocked.Value() == 62);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,bugprone-unchecked-optional-access)

int main() {
  TestASliderHoldsTheValueItIsMadeWith();
  TestANumberThatIsNotFiniteMakesNoSlider();
  TestAMinimumThatIsNotBelowTheMaximumMakesNoSlider();
  TestAValueOutsideTheRangeMakesNoSlider();
  TestTheAppSetsTheValue();
  TestAValueOutsideTheRangeIsRefusedAndChangesNothing();
  TestAStepMovesTheValueToTheNearestAllowedOne();
  TestTheHigherOfTwoValuesEquallyCloseWins();
  TestTheMaximumIsAllowedThoughNoStepEndsThere();
  TestAStepOutsideItsRangeIsRefusedAndChangesNothing();
  TestAStepAsWideAsTheRangeIsTaken();
  TestWithNoStepEveryNumberInTheRangeIsAllowed();
  TestAValueTheAppSetsMovesToAnAllowedOne();
  TestAValueOutsideANewRangeMovesIntoIt();
  TestARangeThatCannotHoldIsRefusedAndChangesNothing();
  TestTheShareIsTheValuesPlaceInTheRange();
  TestARangeWiderThanADoubleStillHasAShare();
  TestAPressOffTheKnobMovesTheKnobThere();
  TestAPressOnTheKnobKeepsThePointPressedUnderThePointer();
  TestAPressBesideTheKnobMovesTheKnobThere();
  TestTheValueStaysAtAnEndWhileThePointerIsPastIt();
  TestAVerticalSlidersMinimumIsAtItsBottom();
  TestAPressOnAVerticalKnobKeepsThePointPressed();
  TestASliderNoLongerThanItsKnobIsNotMovedByThePointer();
  TestAReleasesPlaceCountsAsALastDragAndEndsThePress();
  TestADragOrReleaseWithNoPressDoesNothing();
  TestAReturnToThePressedPlaceGivesExactlyTheOldValue();
  TestACancelEndsThePressAndKeepsTheValue();
  TestANewRuleInMidDragIsKeptAtThePlacePressed();
  TestAnArrowMovesByTheStep();
  TestWithNoStepAnArrowMovesByAHundredthOfTheRange();
  TestAPageKeyMovesByATenthOfTheRange();
  TestAPageKeyMovesByTheStepWhenThatIsMore();
  TestKeysStepThroughARangeWiderThanADouble();
  TestAStepHoldsInARangeWiderThanADouble();
  TestAStepTooFineToCountKeepsTheValue();
  TestHomeAndEndSetTheEnds();
  TestAnyOtherKeyIsNotTheSliders();
  TestAKeyAtAnEndIsTheSlidersThoughNothingChanges();
  TestTheMarksAreOffUntilSetAndOffAgainOnceRemoved();
  TestARefusedFormChangesNothing();
  TestMarksAloneChangeNothingTheStepAllows();
  TestLockingMovesTheValueToAMarkAndUnlockingLeavesIt();
  TestEachNewSetOfAllowedValuesMovesTheValueToTheNearest();
  TestTheStepIsKeptButDecidesNothingWhileLocked();
  TestALockWithNoMarkValuesDoesNothing();
  TestKeysOnALockedSliderGoFromMarkToMarkOfAList();
  TestKeysOnALockedSliderGoFromMarkToMarkOfAnInterval();
  TestAPressAndADragOnALockedSliderJumpFromMarkToMark();
  TestMarksSetInMidDragChangeAFreeKnobsDragNothing();
  return check_status();
}
