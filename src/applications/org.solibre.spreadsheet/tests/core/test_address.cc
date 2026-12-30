// Covers: spreadsheet R4
//
// A cell's address: letters then digits, in either case, leading zeros
// allowed, `A00` and anything outside `A1:Z1000` refused.
#include "core/address.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::spreadsheet::Address;
using solibre::spreadsheet::AddressText;
using solibre::spreadsheet::ParseAddress;
using solibre::testing::Expect;

void TestAnAddressIsAColumnLetterAndARowNumber() {
  Expect(ParseAddress("A1") == (Address{.row = 0, .column = 0}));
  Expect(ParseAddress("B7") == (Address{.row = 6, .column = 1}));
  Expect(ParseAddress("Z1000") == (Address{.row = 999, .column = 25}));
  Expect(ParseAddress("z1000") == (Address{.row = 999, .column = 25}));
}

void TestLeadingZerosOfTheRowAreAllowedButRowZeroIsNot() {
  Expect(ParseAddress("A01") == (Address{.row = 0, .column = 0}));
  Expect(ParseAddress("a0001") == (Address{.row = 0, .column = 0}));
  Expect(!ParseAddress("A00").has_value());
  Expect(!ParseAddress("A0").has_value());
}

void TestAnAddressOutsideTheSheetOrNotOneIsRefused() {
  Expect(!ParseAddress("AA1").has_value());
  Expect(!ParseAddress("A1001").has_value());
  Expect(!ParseAddress("A99999999999999999999").has_value());
  Expect(!ParseAddress("A").has_value());
  Expect(!ParseAddress("1A").has_value());
  Expect(!ParseAddress("A1B").has_value());
  Expect(!ParseAddress("").has_value());
  Expect(!ParseAddress("A-1").has_value());
  Expect(!ParseAddress("A 1").has_value());
}

void TestAnAddressIsWrittenInCapitals() {
  Expect(AddressText({.row = 0, .column = 0}) == "A1");
  Expect(AddressText({.row = 999, .column = 25}) == "Z1000");
  Expect(AddressText({.row = 6, .column = 1}) == "B7");
}

void TestTheIndexRunsRowByRow() {
  Expect((Address{.row = 0, .column = 0}).Index() == 0);
  Expect((Address{.row = 0, .column = 25}).Index() == 25);
  Expect((Address{.row = 1, .column = 0}).Index() == 26);
  Expect(solibre::spreadsheet::AddressOfIndex(27) ==
         (Address{.row = 1, .column = 1}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestAnAddressIsAColumnLetterAndARowNumber();
  TestLeadingZerosOfTheRowAreAllowedButRowZeroIsNot();
  TestAnAddressOutsideTheSheetOrNotOneIsRefused();
  TestAnAddressIsWrittenInCapitals();
  TestTheIndexRunsRowByRow();
  return check_status();
}
