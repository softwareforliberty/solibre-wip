// Covers: spreadsheet R15
//
// A number fitted to its cell, over fake measures: 8 units a character, and
// one in which a `0` is narrower than the other characters, as in a font with
// proportional digits.
#include "core/number_fit.h"

#include <cstddef>
#include <string>
#include <string_view>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The numbers are the cases' widths and digits.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::FitNumber;
using solibre::testing::Expect;

// A 100-unit column less its padding of 4 on each side.
constexpr double kCell = 92;

double EightEach(std::string_view text) {
  return 8.0 * static_cast<double>(text.size());
}

// Each character 8 units, but a `0` 2 and a `.` 4.
double NarrowZeros(std::string_view text) {
  double width = 0;
  for (const char character : text) {
    if (character == '0') {
      width += 2.0;
    } else {
      width += character == '.' ? 4.0 : 8.0;
    }
  }
  return width;
}

std::string Fit(std::string_view digits, double width = kCell) {
  return FitNumber(digits, width, EightEach);
}

void TestPlainNumbersAreShownAsTheyAre() {
  Expect(Fit("1234.5") == "1234.5");
  Expect(Fit("-1234.5") == "-1234.5");
  Expect(Fit("0.001") == "0.001");
  Expect(Fit("0") == "0");
  Expect(Fit("42") == "42");
  Expect(Fit("100") == "100");
  Expect(Fit("-0") == "0");
  Expect(Fit("0.00001") == "0.00001");
}

// R15's acceptance lines.
void TestTheAcceptanceLines() {
  // =0.1+0.2 shows 0.3
  Expect(Fit("0.30000000000000004") == "0.3");
  // =1/3 shows as many 3s as fit
  Expect(Fit("0.3333333333333333") == "0.333333333");
  Expect(Fit("0.3333333333333333", 1000) == "0.333333333333333");
  // =10^12 in a 100-unit column shows in scientific
  Expect(Fit("1000000000000") == "1E+12");
  // =999999999999999.9 is scientific
  Expect(Fit("999999999999999.9") == "1E+15");
  // 0.125 in a cell that fits 0.12 but not 0.125 shows 0.13
  Expect(Fit("0.125", 32) == "0.13");
}

void TestHalfRoundsAwayFromZero() {
  Expect(Fit("-0.125", 40) == "-0.13");
  Expect(Fit("0.125", 40) == "0.125");
  Expect(Fit("0.995", 32) == "1");
  Expect(Fit("-0.995", 40) == "-1");
  Expect(Fit("0.0049", 40) == "0.005");
}

void TestLargeAndSmallNumbersAreScientific() {
  Expect(Fit("1.5e+20") == "1.5E+20");
  Expect(Fit("1.5e20") == "1.5E+20");
  Expect(Fit("-2e-07") == "-2E-7");
  Expect(Fit("1000000000000000") == "1E+15");
  Expect(Fit("9.9999999999999e-06", 1000) == "9.9999999999999E-6");
  // 7 digits fit, and round up.
  Expect(Fit("9.9999999999999e-06") == "1E-5");
  Expect(Fit("1e-05") == "0.00001");
  Expect(Fit("9.99e-06") == "9.99E-6");
}

void TestANumberThatDoesNotFitAtAllIsHashes() {
  Expect(Fit("1.5e+20", 30) == "###");
  Expect(Fit("123456789012", 16) == "###");
  Expect(Fit("5", 4) == "###");
  Expect(Fit("5", 8) == "5");
}

// A plain decimal whose integer part doesn't fit is scientific, never rounded
// into its integer part (bug-reviewer 10).
void TestAPlainNumberIsNeverRoundedIntoItsIntegerPart() {
  Expect(Fit("123456", 40) == "1E+5");
  Expect(Fit("123456", 48) == "123456");
  Expect(Fit("123456.7", 48) == "123457");
  Expect(Fit("1234567", 32) == "1E+6");
  // A 0 narrower than the other digits: 123500 would fit 40 units, and
  // 123456 would not. It is the number itself or scientific.
  const std::string shown = FitNumber("123456", 40, NarrowZeros);
  Expect(shown != "123500" && shown != "123000" && shown != "120000" &&
         shown != "100000");
  Expect(shown == "1E+5");
}

// A plain number below 1 may lose digits to the right of its point, down to
// one.
void TestAFractionKeepsAsManyDigitsAsFit() {
  Expect(Fit("0.123456789", 48) == "0.1235");
  Expect(Fit("0.123456789", 40) == "0.123");
  Expect(Fit("0.123456789", 32) == "0.12");
  Expect(Fit("0.123456789", 24) == "0.1");
  Expect(Fit("0.123456789", 16) == "###");
  Expect(Fit("12.3456789", 40) == "12.35");
}

void TestTheExponentIsReadBoundedNotByStoi() {
  Expect(Fit("1e+99999999999999999999") == "###" ||
         Fit("1e+99999999999999999999").find('E') != std::string::npos);
  Expect(Fit("1e-99999999999999999999") == "###" ||
         Fit("1e-99999999999999999999").find('E') != std::string::npos);
  Expect(Fit("1e+308", 200) == "1E+308");
  Expect(Fit("5e-324", 200) == "5E-324");
}

void TestLeadingZerosOfTheDigitsAreNotSignificant() {
  Expect(Fit("0.0001234") == "0.0001234");
  Expect(Fit("00012.5") == "12.5");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestPlainNumbersAreShownAsTheyAre();
  TestTheAcceptanceLines();
  TestHalfRoundsAwayFromZero();
  TestLargeAndSmallNumbersAreScientific();
  TestANumberThatDoesNotFitAtAllIsHashes();
  TestAPlainNumberIsNeverRoundedIntoItsIntegerPart();
  TestAFractionKeepsAsManyDigitsAsFit();
  TestTheExponentIsReadBoundedNotByStoi();
  TestLeadingZerosOfTheDigitsAreNotSignificant();
  return check_status();
}
