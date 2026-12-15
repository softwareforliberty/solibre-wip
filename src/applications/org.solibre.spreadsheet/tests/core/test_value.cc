// Covers: spreadsheet R5, R7
//
// A value: empty, a number, a text or an error, and the errors' codes.
#include "core/value.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::spreadsheet::ErrorCode;
using solibre::spreadsheet::ErrorText;
using solibre::spreadsheet::Value;
using solibre::spreadsheet::ValueKind;
using solibre::testing::Expect;

void TestEachErrorHasItsCode() {
  Expect(ErrorText(ErrorCode::kRef) == "#REF!");
  Expect(ErrorText(ErrorCode::kDivZero) == "#DIV/0!");
  Expect(ErrorText(ErrorCode::kName) == "#NAME?");
  Expect(ErrorText(ErrorCode::kValue) == "#VALUE!");
  Expect(ErrorText(ErrorCode::kCycle) == "#CYCLE!");
  Expect(ErrorText(ErrorCode::kParse) == "#ERROR!");
}

void TestTheConstructorsMakeEachKind() {
  Expect(Value::Empty().kind == ValueKind::kEmpty);
  Expect(Value::Number(2.5).number == 2.5);
  Expect(Value::Text("hi").text == "hi");
  Expect(Value::Error(ErrorCode::kName).IsError());
  Expect(Value::Error(ErrorCode::kName).error == ErrorCode::kName);
  Expect(!Value::Number(1).IsError());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestEachErrorHasItsCode();
  TestTheConstructorsMakeEachKind();
  return check_status();
}
