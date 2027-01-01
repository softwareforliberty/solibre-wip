// Covers: basic-widgets R20, R21, R22, R24, R25, R26, R27
//
// A number field's range, value and typed text: the defaults, what each limit
// refuses, the rounding and clamping of a new range and a set value, and what
// reading, committing and stepping make of typed text.
#include <limits>

#include <solibre/toolkit/error.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/number_field_model.h"

// The numbers are the spec's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::NumberFieldModel;
using solibre::toolkit::detail::StepDirection;

void TestANumberFieldStartsAtNothing() {
  const NumberFieldModel model;

  Expect(model.Value() == 0);
  Expect(model.Text() == "0");
}

void TestASetValueIsRoundedToThePlacesFirst() {
  NumberFieldModel model;

  Expect(model.SetValue(2.5).has_value());

  Expect(model.Value() == 3);
  Expect(model.Text() == "3");
}

void TestAValueTheAppSetsOutsideTheRangeOrNotFiniteIsRefused() {
  NumberFieldModel model;
  Expect(model.SetValue(7).has_value());

  for (const double value :
       {-1.0, 101.0, 1e300, std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::quiet_NaN()}) {
    const auto set = model.SetValue(value);
    Expect(!set.has_value() && set.error() == Error::kOutOfRange);
  }

  Expect(model.Value() == 7);
}

// At 6 places the farthest limit is the largest count there is.
void TestAValueBeyondTheFarthestLimitIsRefusedAtSixPlaces() {
  NumberFieldModel model;
  Expect(model.SetRange(-1e9, 1e9, 1, 6).has_value());

  for (const double value : {2e9, -5e20, 1000000000.000001}) {
    const auto set = model.SetValue(value);
    Expect(!set.has_value() && set.error() == Error::kOutOfRange);
    Expect(model.Value() == 0);
  }
  // This rounds to the limit.
  Expect(model.SetValue(1000000000.0000001).has_value());
  Expect(model.Value() == 1e9);
}

void TestAValueIsRefusedByWhatItRoundsTo() {
  NumberFieldModel model;

  Expect(model.SetValue(100.4).has_value());
  Expect(model.Value() == 100);
  Expect(model.SetValue(-0.4).has_value());
  Expect(model.Text() == "0");
  Expect(!model.SetValue(100.5).has_value());
  Expect(!model.SetValue(-0.5).has_value());
}

void TestANewRangeRoundsTheValueToItsPlaces() {
  NumberFieldModel model;
  Expect(model.SetRange(0, 100, 1, 2).has_value());
  Expect(model.SetValue(0.55).has_value());
  Expect(model.Text() == "0.55");

  Expect(model.SetRange(0, 10, 1, 0).has_value());

  Expect(model.Value() == 1);
  Expect(model.Text() == "1");
}

void TestANewRangeMovesAValueOutsideItToTheNearestLimit() {
  NumberFieldModel model;
  Expect(model.SetValue(50).has_value());

  Expect(model.SetRange(60, 80, 1, 0).has_value());
  Expect(model.Value() == 60);

  Expect(model.SetRange(-5, 20, 1, 0).has_value());
  Expect(model.Value() == 20);

  // Rounded first, then clamped: 20 at one place stays within 20.04, which
  // rounds to 20.0.
  Expect(model.SetRange(20.04, 30, 1, 1).has_value());
  Expect(model.Text() == "20.0");
}

// Whether `model` refuses the range, and keeps its value of 7 at no places.
bool Refuses(NumberFieldModel &model, double least, double greatest,
             double step, int places) {
  const auto set = model.SetRange(least, greatest, step, places);
  return !set.has_value() && set.error() == Error::kOutOfRange &&
         model.Text() == "7";
}

void TestARangeOutsideTheLimitsIsRefused() {
  constexpr double kInfinity = std::numeric_limits<double>::infinity();
  constexpr double kNotANumber = std::numeric_limits<double>::quiet_NaN();
  constexpr double kMost = 1e9;
  NumberFieldModel model;
  Expect(model.SetValue(7).has_value());

  // Least and greatest: finite, within 10^9 and in order.
  Expect(Refuses(model, -kInfinity, 10, 1, 0));
  Expect(Refuses(model, kNotANumber, 10, 1, 0));
  Expect(Refuses(model, 0, kInfinity, 1, 0));
  Expect(Refuses(model, 0, kNotANumber, 1, 0));
  Expect(Refuses(model, -kMost - 1, 10, 1, 0));
  Expect(Refuses(model, 0, kMost + 1, 1, 0));
  Expect(Refuses(model, 11, 10, 1, 0));
  // Step: finite, at most 10^9 and above 0 once rounded.
  Expect(Refuses(model, 0, 10, kInfinity, 0));
  Expect(Refuses(model, 0, 10, kNotANumber, 0));
  Expect(Refuses(model, 0, 10, kMost + 1, 0));
  Expect(Refuses(model, 0, 10, 0, 0));
  Expect(Refuses(model, 0, 10, -1, 0));
  Expect(Refuses(model, 0, 10, 0.4, 0));
  // Places: 0 to 6.
  Expect(Refuses(model, 0, 10, 1, -1));
  Expect(Refuses(model, 0, 10, 1, 7));
}

void TestARangeAtEachLimitIsTaken() {
  constexpr double kMost = 1e9;
  NumberFieldModel model;

  Expect(model.SetRange(-kMost, kMost, kMost, 6).has_value());
  Expect(model.SetValue(-kMost).has_value());
  Expect(model.Text() == "-1000000000.000000");
  Expect(model.SetRange(5, 5, 0.5, 0).has_value());
  Expect(model.Text() == "5");
  // In order once rounded.
  Expect(!model.SetRange(5.4, 5.1, 0.000001, 6).has_value());
  Expect(model.SetRange(5.4, 5.1, 1, 0).has_value());
}

// A model of 0 to 100 holding `value`, committed.
NumberFieldModel Holding(double value) {
  NumberFieldModel model;
  Expect(model.SetValue(value).has_value());
  return model;
}

void TestTypedTextIsReadAsACommitWouldMakeItAndCommitsNothing() {
  NumberFieldModel model = Holding(10);

  model.Typed(" 25 ");

  Expect(model.Value() == 25);
  Expect(model.Text() == " 25 ");
  model.Typed("250");
  Expect(model.Value() == 100);
  model.Typed("-7.5");
  Expect(model.Value() == 0);
}

void TestACommitTakesANumberAsTheValueAndSaysItChanged() {
  NumberFieldModel model = Holding(10);
  model.Typed("25");

  Expect(model.Commit());

  Expect(model.Text() == "25");
  model.Typed(" 025.4");
  Expect(!model.Commit());
  Expect(model.Text() == "25");
  Expect(!model.Commit());
}

void TestTextThatIsNoNumberLeavesTheValue() {
  NumberFieldModel model = Holding(10);

  for (const char *const text : {"", "1e3", "1,000", "5 px", "-", "."}) {
    model.Typed(text);
    Expect(model.Value() == 10);
    Expect(!model.Commit());
    Expect(model.Text() == "10");
  }
}

void TestAStepMovesTheValueByTheStepAndStopsAtTheLimits() {
  NumberFieldModel model = Holding(8);
  Expect(model.SetRange(0, 10, 5, 0).has_value());

  Expect(model.Step(StepDirection::kUp));
  Expect(model.Text() == "10");
  Expect(!model.Step(StepDirection::kUp));
  Expect(model.Step(StepDirection::kDown));
  Expect(model.Value() == 5);
  Expect(model.Step(StepDirection::kDown));
  Expect(!model.Step(StepDirection::kDown));
  Expect(model.Value() == 0);
}

void TestAStepCommitsTheTypedTextFirst() {
  NumberFieldModel model = Holding(100);
  model.Typed("50");

  Expect(model.Step(StepDirection::kUp));

  Expect(model.Text() == "51");
  // The value ends where the last commit left it, so nothing changed.
  model.Typed("99");
  Expect(model.Commit());
  Expect(model.SetValue(100).has_value());
  model.Typed("99");
  Expect(!model.Step(StepDirection::kUp));
  Expect(model.Text() == "100");
}

void TestAStepIsOpenWhileTheValueAsReadIsShortOfTheLimit() {
  NumberFieldModel model = Holding(100);
  Expect(!model.CanStep(StepDirection::kUp));
  Expect(model.CanStep(StepDirection::kDown));

  model.Typed("50");
  Expect(model.CanStep(StepDirection::kUp));
  model.Typed("0");
  Expect(!model.CanStep(StepDirection::kDown));
  model.Typed("abc");
  Expect(!model.CanStep(StepDirection::kUp));
}

void TestWhatTheAppSetsReplacesTypedTextAndCountsAsCommitted() {
  NumberFieldModel model = Holding(10);
  model.Typed("25");
  Expect(model.SetValue(30).has_value());
  Expect(model.Text() == "30");
  Expect(!model.Commit());

  model.Typed("25");
  Expect(model.SetRange(0, 20, 1, 0).has_value());
  Expect(model.Text() == "20");
  Expect(!model.Commit());

  model.Typed("5");
  Expect(!model.SetValue(21).has_value());
  Expect(!model.SetRange(1, 0, 1, 0).has_value());
  Expect(model.Text() == "5");
}

}  // namespace

int main() {
  TestANumberFieldStartsAtNothing();
  TestASetValueIsRoundedToThePlacesFirst();
  TestAValueTheAppSetsOutsideTheRangeOrNotFiniteIsRefused();
  TestAValueBeyondTheFarthestLimitIsRefusedAtSixPlaces();
  TestAValueIsRefusedByWhatItRoundsTo();
  TestANewRangeRoundsTheValueToItsPlaces();
  TestANewRangeMovesAValueOutsideItToTheNearestLimit();
  TestARangeOutsideTheLimitsIsRefused();
  TestARangeAtEachLimitIsTaken();
  TestTypedTextIsReadAsACommitWouldMakeItAndCommitsNothing();
  TestACommitTakesANumberAsTheValueAndSaysItChanged();
  TestTextThatIsNoNumberLeavesTheValue();
  TestAStepMovesTheValueByTheStepAndStopsAtTheLimits();
  TestAStepCommitsTheTypedTextFirst();
  TestAStepIsOpenWhileTheValueAsReadIsShortOfTheLimit();
  TestWhatTheAppSetsReplacesTypedTextAndCountsAsCommitted();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
