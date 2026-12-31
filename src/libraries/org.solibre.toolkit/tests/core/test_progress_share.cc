// Covers: basic-widgets R5, R6, R9, R10
//
// A progress value's validity, its share of the track and its percentage.
#include "core/progress_share.h"

#include <limits>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are the spec's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::IsShare;
using solibre::toolkit::detail::PercentageText;
using solibre::toolkit::detail::Thousandths;
using solibre::toolkit::detail::WidestPercentage;

void TestAValueFromZeroToOneIsAShare() {
  Expect(IsShare(0));
  Expect(IsShare(0.5));
  Expect(IsShare(1));
  Expect(!IsShare(-0.001));
  Expect(!IsShare(1.001));
  Expect(!IsShare(std::numeric_limits<double>::quiet_NaN()));
  Expect(!IsShare(std::numeric_limits<double>::infinity()));
}

void TestAShareIsItsNearestThousandth() {
  Expect(Thousandths(0) == 0);
  Expect(Thousandths(0.5) == 500);
  Expect(Thousandths(0.0004) == 0);
  Expect(Thousandths(0.0005) == 1);
  Expect(Thousandths(1) == 1000);
}

// R9's acceptance, but for the cap below 100.
void TestAPercentageHasExactlyItsPlaces() {
  Expect(PercentageText(0.5, 0) == "50%");
  Expect(PercentageText(0.29, 0) == "29%");
  Expect(PercentageText(0.125, 0) == "13%");
  Expect(PercentageText(0, 2) == "0.00%");
  Expect(PercentageText(0.123456, 3) == "12.346%");
  Expect(PercentageText(1, 1) == "100.0%");
}

void TestAValueBelowOneNeverShows100() {
  Expect(PercentageText(0.996, 0) == "99%");
  Expect(PercentageText(0.996, 1) == "99.6%");
  Expect(PercentageText(0.9999, 1) == "99.9%");
  Expect(PercentageText(0.9999999999, 3) == "99.999%");
}

void TestTheWidestPercentageIs100AtItsPlaces() {
  Expect(WidestPercentage(0) == "100%");
  Expect(WidestPercentage(1) == "100.0%");
  Expect(WidestPercentage(2) == "100.00%");
  Expect(WidestPercentage(3) == "100.000%");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAValueFromZeroToOneIsAShare();
  TestAShareIsItsNearestThousandth();
  TestAPercentageHasExactlyItsPlaces();
  TestAValueBelowOneNeverShows100();
  TestTheWidestPercentageIs100AtItsPlaces();
  return check_status();
}
