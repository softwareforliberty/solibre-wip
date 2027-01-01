// Covers: slider-follow-ups R2, R3, R6, R29, R30, R32
//
// The values a slider's tick marks stand for, in each of the forms an app can
// say them in, and what each form refuses.
#include "core/mark_values.h"

#include <cmath>
#include <cstddef>
#include <expected>
#include <limits>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "solibre/toolkit/error.h"

// The numbers are ranges, intervals and mark values.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::CheckForm;
using solibre::toolkit::detail::MarkCount;
using solibre::toolkit::detail::MarkForm;
using solibre::toolkit::detail::MarkInterval;
using solibre::toolkit::detail::MarkList;
using solibre::toolkit::detail::MarkPercentage;
using solibre::toolkit::detail::MarkValues;

constexpr double kInfinity = std::numeric_limits<double>::infinity();
constexpr double kNotANumber = std::numeric_limits<double>::quiet_NaN();
constexpr double kSmallest = std::numeric_limits<double>::denorm_min();

// Whether a slider of 0 to 100 refuses `form` with `kOutOfRange`.
bool Refused(const MarkForm &form) {
  const auto checked = CheckForm(form, 0, 100);
  return !checked && checked.error() == Error::kOutOfRange;
}

// Covers: slider-follow-ups R2
void TestAnIntervalThatIsNotAboveZeroIsRefused() {
  for (const double interval : {0.0, -5.0, kInfinity, kNotANumber, kSmallest}) {
    Expect(Refused(MarkInterval{interval}));
  }
}

// Covers: slider-follow-ups R2
void TestAPercentageThatIsNotAboveZeroIsRefused() {
  for (const double percentage :
       {0.0, -5.0, kInfinity, kNotANumber, kSmallest}) {
    Expect(Refused(MarkPercentage{percentage}));
  }
}

// Covers: slider-follow-ups R2
void TestFewerThanTwoMarksAreRefused() {
  Expect(Refused(MarkCount{1}));
  Expect(Refused(MarkCount{0}));
  Expect(Refused(MarkCount{-1}));
}

// Covers: slider-follow-ups R3
void TestAFormItTakesIsGivenBack() {
  Expect(CheckForm(MarkInterval{500}, 0, 100).has_value());
  Expect(CheckForm(MarkPercentage{101}, 0, 100).has_value());
  Expect(CheckForm(MarkCount{1000}, 0, 100).has_value());
}

// Covers: slider-follow-ups R6, R29
void TestAnEvenIntervalMarksBothEndsAndEachMultiple() {
  const MarkValues marks(MarkInterval{25}, 0, 100);
  Expect(marks.Lowest() == 0);
  Expect(marks.Highest() == 100);
  Expect(marks.Even());
  Expect(marks.Intervals() == 4);
}

// Covers: slider-follow-ups R6
void TestAnUnevenIntervalEndsWithAShorterOne() {
  const MarkValues marks(MarkInterval{30}, 0, 100);
  Expect(!marks.Even());
  Expect(marks.Intervals() == 4);
  Expect(marks.ShareAt(3) == 0.9);
  Expect(marks.ShareAt(4) == 1);
}

// Covers: slider-follow-ups R29
void TestAMultipleWithinAMillionthOfTheMaximumIsTheMaximum() {
  for (const double interval : {25.0000001, 24.9999999}) {
    const MarkValues marks(MarkInterval{interval}, 0, 100);
    Expect(marks.Even() && marks.Intervals() == 4);
    Expect(marks.ShareAt(4) == 1);
  }
  Expect(!MarkValues(MarkInterval{25.001}, 0, 100).Even());
}

// Covers: slider-follow-ups R3
void TestAnIntervalAboveTheRangeMarksOnlyTheEnds() {
  for (const MarkForm &form :
       {MarkForm(MarkInterval{500}), MarkForm(MarkPercentage{250})}) {
    const MarkValues marks(form, 0, 100);
    Expect(!marks.Even() && marks.Intervals() == 1);
    Expect(marks.Lowest() == 0 && marks.Highest() == 100);
  }
}

// Covers: slider-follow-ups R29
void TestTheNearestMarkValueIsTheHigherOfTwoEquallyClose() {
  const MarkValues marks(MarkInterval{25}, 0, 100);
  Expect(marks.Nearest(30) == 25);
  Expect(marks.Nearest(40) == 50);
  Expect(marks.Nearest(37.5) == 50);
  Expect(marks.Nearest(-1) == 0);
  Expect(marks.Nearest(101) == 100);
  const MarkValues uneven(MarkInterval{30}, 0, 100);
  Expect(uneven.Nearest(96) == 100);
  Expect(uneven.Nearest(94) == 90);
}

// Covers: slider-follow-ups R29
void TestTheEvenFormsGiveTheSameMarksForTheSameInterval() {
  for (const MarkForm &form :
       {MarkForm(MarkInterval{50}), MarkForm(MarkPercentage{25}),
        MarkForm(MarkCount{5})}) {
    const MarkValues marks(form, 0, 200);
    Expect(marks.Even() && marks.Intervals() == 4);
    for (const double value : {0.0, 50.0, 100.0, 150.0, 200.0}) {
      Expect(marks.Nearest(value + 10) == value);
    }
  }
}

// Covers: slider-follow-ups R6
void TestBelowAndAboveGiveTheNextMarkValue() {
  const MarkValues marks(MarkInterval{30}, 0, 100);
  Expect(marks.Below(60) == 30);
  Expect(marks.Below(100) == 90);
  Expect(marks.Below(61) == 60);
  Expect(marks.Above(60) == 90);
  Expect(marks.Above(90) == 100);
  Expect(marks.Above(59) == 60);
}

// Covers: slider-follow-ups R6
void TestAtAnEndThereIsNoneFurther() {
  const MarkValues marks(MarkInterval{25}, 10, 110);
  Expect(marks.Below(10) == 10);
  Expect(marks.Above(110) == 110);
}

// Covers: slider-follow-ups R29
void TestARangeWiderThanADoubleStillHasItsMarks() {
  const MarkValues marks(MarkInterval{1e307}, -1e308, 1e308);
  Expect(marks.Intervals() == 20);
  Expect(std::abs(marks.Nearest(9e307) - 9e307) < 1e293);
  Expect(MarkValues(MarkPercentage{25}, -1e308, 1e308).Nearest(1) == 0);
}

// Covers: slider-follow-ups R29
void TestAnIntervalTooFineToCountAllowsEveryNumber() {
  const MarkValues marks(MarkInterval{2 * kSmallest}, 0, 100);
  Expect(!marks.Even() && std::isinf(marks.Intervals()));
  Expect(marks.Nearest(50.5) == 50.5);
  Expect(marks.Nearest(101) == 100);
  Expect(marks.Below(50) == 50);
  Expect(marks.Above(50) == 50);
}

// The values `CheckForm` keeps of a list on a slider of 0 to 100.
std::vector<double> Kept(const std::vector<double> &values) {
  const auto checked = CheckForm(MarkList{values}, 0, 100);
  Expect(checked.has_value());
  return checked ? std::get<MarkList>(*checked).values : std::vector<double>{};
}

// Covers: slider-follow-ups R32
void TestAListIsKeptInOrderWithEachValueOnce() {
  Expect(Kept({50, 10, 0, 50, 100}) == (std::vector<double>{0, 10, 50, 100}));
  Expect(Kept({}).empty());
}

// `count` different values within 0 to 100.
std::vector<double> Different(int count) {
  std::vector<double> values;
  values.reserve(static_cast<std::size_t>(count));
  for (int i = 0; i < count; ++i) {
    values.push_back(i / 2.0);
  }
  return values;
}

// Covers: slider-follow-ups R2
void TestAListWithAValueItDoesNotTakeIsRefused() {
  for (const double value : {-1.0, 100.5, kInfinity, kNotANumber}) {
    Expect(Refused(MarkList{{0, value}}));
  }
}

// Covers: slider-follow-ups R2, R32
void TestAListHoldsAHundredAndOneDifferentValuesAndNoMore() {
  Expect(Kept(Different(101)).size() == 101);
  Expect(Refused(MarkList{Different(102)}));
  std::vector<double> repeated = Different(101);
  repeated.insert(repeated.end(), {0, 0.5, 1});
  Expect(Kept(repeated).size() == 101);
}

// Covers: slider-follow-ups R29, R32
void TestAListMarksOnlyItsValues() {
  const MarkValues marks(MarkList{{20, 60}}, 0, 100);
  Expect(!marks.Empty() && !marks.Even());
  Expect(marks.Lowest() == 20 && marks.Highest() == 60);
  Expect(marks.Listed().has_value() && marks.Listed()->size() == 2);
  Expect(!MarkValues(MarkInterval{25}, 0, 100).Listed().has_value());
}

// Covers: slider-follow-ups R32
void TestAListsNearestValueIsTheHigherOfTwoEquallyClose() {
  const MarkValues marks(MarkList{{0, 10, 50, 100}}, 0, 100);
  Expect(marks.Nearest(20) == 10);
  Expect(marks.Nearest(30) == 50);
  Expect(marks.Nearest(76) == 100);
  const MarkValues two(MarkList{{20, 60}}, 0, 100);
  Expect(two.Nearest(0) == 20);
  Expect(two.Nearest(90) == 60);
}

// Covers: slider-follow-ups R32
void TestBelowAndAboveGiveTheNextListedValue() {
  const MarkValues marks(MarkList{{0, 10, 50, 100}}, 0, 100);
  Expect(marks.Below(10) == 0);
  Expect(marks.Above(10) == 50);
  Expect(marks.Below(30) == 10);
  Expect(marks.Below(0) == 0);
  Expect(marks.Above(100) == 100);
}

// Covers: slider-follow-ups R30
void TestAListsValuesOutsideTheRangeHaveNoMarkUntilItHoldsThemAgain() {
  const MarkList list{{10, 50, 90}};
  const MarkValues narrow(list, 0, 60);
  Expect(narrow.Highest() == 50);
  Expect(narrow.Listed().has_value() && narrow.Listed()->size() == 2);
  Expect(narrow.Nearest(60) == 50);
  Expect(narrow.Above(50) == 50);
  Expect(MarkValues(list, 95, 100).Empty());
  Expect(MarkValues(MarkList{}, 0, 100).Empty());
  Expect(MarkValues(list, 0, 100).Highest() == 90);
}

// Covers: slider-follow-ups R8
void TestAValuesShareOfTheRangeIsFromItsMinimumToItsMaximum() {
  const MarkValues marks(MarkList{{}}, -50, 150);
  Expect(marks.ShareOfValue(-50) == 0);
  Expect(marks.ShareOfValue(0) == 0.25);
  Expect(marks.ShareOfValue(150) == 1);
  constexpr double kWidest = std::numeric_limits<double>::max();
  Expect(MarkValues(MarkList{{}}, -kWidest, kWidest).ShareOfValue(0) == 0.5);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnIntervalThatIsNotAboveZeroIsRefused();
  TestAPercentageThatIsNotAboveZeroIsRefused();
  TestFewerThanTwoMarksAreRefused();
  TestAFormItTakesIsGivenBack();
  TestAnEvenIntervalMarksBothEndsAndEachMultiple();
  TestAnUnevenIntervalEndsWithAShorterOne();
  TestAMultipleWithinAMillionthOfTheMaximumIsTheMaximum();
  TestAnIntervalAboveTheRangeMarksOnlyTheEnds();
  TestTheNearestMarkValueIsTheHigherOfTwoEquallyClose();
  TestTheEvenFormsGiveTheSameMarksForTheSameInterval();
  TestBelowAndAboveGiveTheNextMarkValue();
  TestAtAnEndThereIsNoneFurther();
  TestARangeWiderThanADoubleStillHasItsMarks();
  TestAnIntervalTooFineToCountAllowsEveryNumber();
  TestAListIsKeptInOrderWithEachValueOnce();
  TestAListWithAValueItDoesNotTakeIsRefused();
  TestAListHoldsAHundredAndOneDifferentValuesAndNoMore();
  TestAListMarksOnlyItsValues();
  TestAListsNearestValueIsTheHigherOfTwoEquallyClose();
  TestBelowAndAboveGiveTheNextListedValue();
  TestAListsValuesOutsideTheRangeHaveNoMarkUntilItHoldsThemAgain();
  TestAValuesShareOfTheRangeIsFromItsMinimumToItsMaximum();
  return check_status();
}
