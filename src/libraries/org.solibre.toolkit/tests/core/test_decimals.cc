// Covers: basic-widgets R9, R20, R21
//
// Rounding to decimal places, a number's text and reading typed text, by the
// spec's Numbers.
#include "core/decimals.h"

#include <array>
#include <cstdint>
#include <utility>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are the spec's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::Decimal;
using solibre::toolkit::detail::kLargestCount;
using solibre::toolkit::detail::ParseDecimal;
using solibre::toolkit::detail::RoundTo;
using solibre::toolkit::detail::TextOf;
using solibre::toolkit::detail::ValueOf;

void TestANumberIsRoundedToTheNearestCountOfItsPlaces() {
  Expect(RoundTo(0.29, 2) == Decimal{.count = 29, .places = 2});
  Expect(RoundTo(2.34, 1) == Decimal{.count = 23, .places = 1});
  Expect(RoundTo(2.36, 1) == Decimal{.count = 24, .places = 1});
  Expect(RoundTo(7, 3) == Decimal{.count = 7000, .places = 3});
}

// A half is what the shortest digits say: 1.005 is a hair below it in binary.
void TestAHalfIsRoundedAwayFromZero() {
  Expect(RoundTo(1.005, 2) == Decimal{.count = 101, .places = 2});
  Expect(RoundTo(-1.005, 2) == Decimal{.count = -101, .places = 2});
  Expect(RoundTo(2.5, 0) == Decimal{.count = 3, .places = 0});
  Expect(RoundTo(-2.5, 0) == Decimal{.count = -3, .places = 0});
  Expect(RoundTo(0.0000005, 6) == Decimal{.count = 1, .places = 6});
  Expect(RoundTo(-0.4, 0) == Decimal{.count = 0, .places = 0});
}

void TestANumberTooLargeIsOneBeyondTheLargestCount() {
  constexpr std::int64_t kBeyond = kLargestCount + 1;
  Expect(RoundTo(1e300, 0) == Decimal{.count = kBeyond, .places = 0});
  Expect(RoundTo(2e9, 6) == Decimal{.count = kBeyond, .places = 6});
  Expect(RoundTo(-2e9, 6) == Decimal{.count = -kBeyond, .places = 6});
  Expect(RoundTo(1e9, 6) == Decimal{.count = kLargestCount, .places = 6});
}

void TestATextHasExactlyItsPlaces() {
  Expect(TextOf({.count = 29, .places = 0}) == "29");
  Expect(TextOf({.count = 1000, .places = 1}) == "100.0");
  Expect(TextOf({.count = 5, .places = 1}) == "0.5");
  Expect(TextOf({.count = -5, .places = 2}) == "-0.05");
  Expect(TextOf(RoundTo(-0.001, 2)) == "0.00");
  Expect(TextOf({.count = kLargestCount, .places = 6}) == "1000000000.000000");
}

void TestTypedTextIsReadAsItsNumber() {
  const std::array<std::pair<const char *, std::int64_t>, 9> good{{
      {"7", 700},
      {" 7", 700},
      {"  7  ", 700},
      {".5", 50},
      {"-3.", -300},
      {"+2.5", 250},
      {"-0.005", -1},
      {"-0.001", 0},
      {"99999999999999999999", kLargestCount + 1},
  }};
  for (const auto &[text, count] : good) {
    Expect(ParseDecimal(text, 2) == Decimal{.count = count, .places = 2}, text);
  }
}

void TestTextThatIsNoNumberIsNotRead() {
  for (const char *text : {"", "   ", ".", "-", "+", "1e3", "1,000", "5 px",
                           "1.2.3", "--1", "+-1", "1-", "\t7", "- 7", "0x10"}) {
    Expect(!ParseDecimal(text, 2).has_value(), text);
  }
}

void TestACountsValueIsTheNearestDouble() {
  Expect(ValueOf({.count = 29, .places = 2}) == 0.29);
  Expect(ValueOf({.count = -3, .places = 0}) == -3.0);
  Expect(ValueOf({.count = 1, .places = 6}) == 0.000001);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestANumberIsRoundedToTheNearestCountOfItsPlaces();
  TestAHalfIsRoundedAwayFromZero();
  TestANumberTooLargeIsOneBeyondTheLargestCount();
  TestATextHasExactlyItsPlaces();
  TestTypedTextIsReadAsItsNumber();
  TestTextThatIsNoNumberIsNotRead();
  TestACountsValueIsTheNearestDouble();
  return check_status();
}
