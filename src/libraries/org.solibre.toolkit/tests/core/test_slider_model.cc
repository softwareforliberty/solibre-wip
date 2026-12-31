// Covers: canvas-slider R12
//
// The rules of a slider's value: its range and step, and what the app's calls
// and the user's input make of the value.
#include "core/slider_model.h"

#include <expected>
#include <limits>
#include <optional>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "solibre/toolkit/error.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,bugprone-unchecked-optional-access)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::Error;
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
  return check_status();
}
