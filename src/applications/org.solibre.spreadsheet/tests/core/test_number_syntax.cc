// Covers: spreadsheet R2, R15
//
// Number syntax read and written locale-free; R2's classification of an
// input, byte for byte.
#include "core/number_syntax.h"

#include <limits>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/value.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::spreadsheet::Classify;
using solibre::spreadsheet::DigitBuffer;
using solibre::spreadsheet::InputKind;
using solibre::spreadsheet::IsNumberSyntax;
using solibre::spreadsheet::NumberDigits;
using solibre::spreadsheet::ParseNumber;
using solibre::testing::Expect;

void TestNumberSyntaxIsSignDigitsDotAndExponent() {
  for (const std::string_view ok :
       {"1", "-1", "+1", "1.5", ".5", "5.", "-.5e3", "1e5", "1E+5", "1e-5",
        "007", "1.", "+.1E-0"}) {
    Expect(IsNumberSyntax(ok), std::string(ok));
  }
  for (const std::string_view bad :
       {"", "-", "+", ".", "e5", "1e", "1e+", "1.2.3", " 1", "1 ", "1,5",
        "0x10", "inf", "nan", "1e5.5", "--1", "1_000", "\xC2\xA0\x31"}) {
    Expect(!IsNumberSyntax(bad), std::string(bad));
  }
}

void TestANumberIsTheNearestDouble() {
  Expect(ParseNumber("0.1") == 0.1);
  Expect(ParseNumber("-1234.5") == -1234.5);
  Expect(ParseNumber("1e3") == 1000.0);
  Expect(ParseNumber("5.") == 5.0);
  Expect(ParseNumber("9007199254740993") == 9007199254740992.0);
}

void TestANumberThatIsNotFiniteIsNotANumber() {
  Expect(!ParseNumber("1e999").has_value());
  Expect(!ParseNumber("-1e999").has_value());
  Expect(ParseNumber("1e-999") == 0.0);
}

void TestANumberOfManyDigitsIsReadFromABoundedBuffer() {
  const std::string long_digits(1024, '1');
  Expect(!ParseNumber(long_digits + "0").has_value());  // 1,025 bytes
  const std::string fits = "0." + std::string(1000, '0') + "1";
  Expect(ParseNumber(fits).has_value());
}

void TestDigitsAreTheShortestThatReadBack() {
  DigitBuffer buffer;
  Expect(NumberDigits(0.1 + 0.2, buffer) == "0.30000000000000004");
  Expect(NumberDigits(0.5, buffer) == "0.5");
  Expect(NumberDigits(-1234.5, buffer) == "-1234.5");
  Expect(NumberDigits(100, buffer) == "100");
  Expect(NumberDigits(1e21, buffer) == "1e+21");
}

void TestMinusZeroIsZero() {
  DigitBuffer buffer;
  Expect(NumberDigits(-0.0, buffer) == "0");
  Expect(NumberDigits(0.0, buffer) == "0");
}

void TestTheLongestNumberFitsTheBuffer() {
  DigitBuffer buffer;
  const std::string_view longest =
      NumberDigits(-std::numeric_limits<double>::max(), buffer);
  Expect(longest.size() < sizeof buffer);
  Expect(ParseNumber(longest) == -std::numeric_limits<double>::max());
  const std::string_view tiny =
      NumberDigits(-std::numeric_limits<double>::denorm_min(), buffer);
  Expect(ParseNumber(tiny) == -std::numeric_limits<double>::denorm_min());
}

void TestAnInputIsClassifiedByItsFirstBytesAndItsSyntax() {
  Expect(Classify("") == InputKind::kEmpty);
  Expect(Classify("=1+2") == InputKind::kFormula);
  Expect(Classify("=") == InputKind::kFormula);
  Expect(Classify("12") == InputKind::kNumber);
  Expect(Classify("-1.5e3") == InputKind::kNumber);
  Expect(Classify("1e999") == InputKind::kText);
  Expect(Classify(" 12") == InputKind::kText);
  Expect(Classify("12 ") == InputKind::kText);
  Expect(Classify("abc") == InputKind::kText);
  Expect(Classify("'=1") == InputKind::kText);
  Expect(Classify(" =1") == InputKind::kText);
  Expect(Classify(" ") == InputKind::kText);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestNumberSyntaxIsSignDigitsDotAndExponent();
  TestANumberIsTheNearestDouble();
  TestANumberThatIsNotFiniteIsNotANumber();
  TestANumberOfManyDigitsIsReadFromABoundedBuffer();
  TestDigitsAreTheShortestThatReadBack();
  TestMinusZeroIsZero();
  TestTheLongestNumberFitsTheBuffer();
  TestAnInputIsClassifiedByItsFirstBytesAndItsSyntax();
  return check_status();
}
