// Covers: basic-widgets R20, R27
//
// A stepper's range and value: the defaults, what each limit refuses, and the
// rounding and clamping of a new range and a set value.
#include <limits>

#include <solibre/toolkit/error.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/stepper_model.h"

// The numbers are the spec's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::StepperModel;

void TestAStepperStartsAtNothing() {
  const StepperModel model;

  Expect(model.Value() == 0);
  Expect(model.Text() == "0");
}

void TestASetValueIsRoundedToThePlacesFirst() {
  StepperModel model;

  Expect(model.SetValue(2.5).has_value());

  Expect(model.Value() == 3);
  Expect(model.Text() == "3");
}

void TestAValueTheAppSetsOutsideTheRangeOrNotFiniteIsRefused() {
  StepperModel model;
  Expect(model.SetValue(7).has_value());

  for (const double value :
       {-1.0, 101.0, 1e300, std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::quiet_NaN()}) {
    const auto set = model.SetValue(value);
    Expect(!set.has_value() && set.error() == Error::kOutOfRange);
  }

  Expect(model.Value() == 7);
}

void TestAValueIsRefusedByWhatItRoundsTo() {
  StepperModel model;

  Expect(model.SetValue(100.4).has_value());
  Expect(model.Value() == 100);
  Expect(model.SetValue(-0.4).has_value());
  Expect(model.Text() == "0");
  Expect(!model.SetValue(100.5).has_value());
  Expect(!model.SetValue(-0.5).has_value());
}

void TestANewRangeRoundsTheValueToItsPlaces() {
  StepperModel model;
  Expect(model.SetRange(0, 100, 1, 2).has_value());
  Expect(model.SetValue(0.55).has_value());
  Expect(model.Text() == "0.55");

  Expect(model.SetRange(0, 10, 1, 0).has_value());

  Expect(model.Value() == 1);
  Expect(model.Text() == "1");
}

void TestANewRangeMovesAValueOutsideItToTheNearestLimit() {
  StepperModel model;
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
bool Refuses(StepperModel &model, double least, double greatest, double step,
             int places) {
  const auto set = model.SetRange(least, greatest, step, places);
  return !set.has_value() && set.error() == Error::kOutOfRange &&
         model.Text() == "7";
}

void TestARangeOutsideTheLimitsIsRefused() {
  constexpr double kInfinity = std::numeric_limits<double>::infinity();
  constexpr double kNotANumber = std::numeric_limits<double>::quiet_NaN();
  constexpr double kMost = 1e9;
  StepperModel model;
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
  StepperModel model;

  Expect(model.SetRange(-kMost, kMost, kMost, 6).has_value());
  Expect(model.SetValue(-kMost).has_value());
  Expect(model.Text() == "-1000000000.000000");
  Expect(model.SetRange(5, 5, 0.5, 0).has_value());
  Expect(model.Text() == "5");
  // In order once rounded.
  Expect(!model.SetRange(5.4, 5.1, 0.000001, 6).has_value());
  Expect(model.SetRange(5.4, 5.1, 1, 0).has_value());
}

}  // namespace

int main() {
  TestAStepperStartsAtNothing();
  TestASetValueIsRoundedToThePlacesFirst();
  TestAValueTheAppSetsOutsideTheRangeOrNotFiniteIsRefused();
  TestAValueIsRefusedByWhatItRoundsTo();
  TestANewRangeRoundsTheValueToItsPlaces();
  TestANewRangeMovesAValueOutsideItToTheNearestLimit();
  TestARangeOutsideTheLimitsIsRefused();
  TestARangeAtEachLimitIsTaken();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
