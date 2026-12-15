// Covers: spreadsheet R14, R15
//
// What a cell shows: nothing for an empty one, its input for a text, the
// shortest digits of a number, an error's code; each line break a space; at
// most 256 bytes, cut on a character boundary; built with no allocation.
#include "core/shown.h"

#include <string>
#include <string_view>
#include <type_traits>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/value.h"
#include "sheet_fixtures.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::spreadsheet::ErrorCode;
using solibre::spreadsheet::Shown;
using solibre::spreadsheet::ShownKind;
using solibre::spreadsheet::ShownOf;
using solibre::spreadsheet::Value;
using solibre::spreadsheet::testing::At;
using solibre::spreadsheet::testing::Typed;
using solibre::testing::Expect;

static_assert(std::is_trivially_copyable_v<Shown>,
              "a shown text is built in a fixed buffer, with no allocation");

std::string Text(const Shown &shown) { return std::string(shown.text()); }

void TestAnEmptyValueShowsNothingStartAligned() {
  const Shown shown = ShownOf(Value::Empty());
  Expect(shown.text().empty());
  Expect(shown.kind == ShownKind::kStart);
}

void TestANumberShowsItsShortestDigitsAndIsANumberKind() {
  Expect(Text(ShownOf(Value::Number(0.5))) == "0.5");
  Expect(Text(ShownOf(Value::Number(-1234.5))) == "-1234.5");
  Expect(Text(ShownOf(Value::Number(0.1 + 0.2))) == "0.30000000000000004");
  Expect(Text(ShownOf(Value::Number(-0.0))) == "0");
  Expect(Text(ShownOf(Value::Number(1e21))) == "1e+21");
  Expect(ShownOf(Value::Number(3)).kind == ShownKind::kNumber);
}

void TestAnErrorShowsItsCodeStartAligned() {
  const Shown shown = ShownOf(Value::Error(ErrorCode::kDivZero));
  Expect(Text(shown) == "#DIV/0!");
  Expect(shown.kind == ShownKind::kStart);
  Expect(Text(ShownOf(Value::Error(ErrorCode::kParse))) == "#ERROR!");
}

void TestATextShowsItselfWithEachLineBreakAsOneSpace() {
  Expect(Text(ShownOf(Value::Text("abc"))) == "abc");
  Expect(Text(ShownOf(Value::Text(" a b "))) == " a b ");
  Expect(Text(ShownOf(Value::Text("a\r\nb"))) == "a b");
  Expect(Text(ShownOf(Value::Text("a\rb\nc"))) == "a b c");
  Expect(Text(ShownOf(Value::Text("a\n\nb"))) == "a  b");
  Expect(Text(ShownOf(Value::Text("a\n\rb"))) == "a  b");
  Expect(Text(ShownOf(Value::Text("\r\n"))) == " ");
  Expect(ShownOf(Value::Text("x")).kind == ShownKind::kStart);
}

void TestATextOver256BytesIsCutThere() {
  const std::string long_text(1024, 'a');
  Expect(Text(ShownOf(Value::Text(long_text))) == std::string(256, 'a'));
  Expect(Text(ShownOf(Value::Text(std::string(256, 'a')))).size() == 256);
  Expect(Text(ShownOf(Value::Text(std::string(255, 'a')))).size() == 255);
}

void TestTheCutNeverSplitsACharacter() {
  // A two-byte character that would end past the limit.
  const std::string two = std::string(255, 'a') + "\xC3\xA9" + "tail";
  Expect(Text(ShownOf(Value::Text(two))) == std::string(255, 'a'));
  // A three-byte character with its first byte last and with two bytes in.
  const std::string three_a = std::string(255, 'a') + "\xE2\x82\xAC";
  Expect(Text(ShownOf(Value::Text(three_a))) == std::string(255, 'a'));
  const std::string three_b = std::string(254, 'a') + "\xE2\x82\xAC";
  Expect(Text(ShownOf(Value::Text(three_b))) == std::string(254, 'a'));
  // A character that ends exactly at the limit stays.
  const std::string fits = std::string(254, 'a') + "\xC3\xA9" + "tail";
  Expect(Text(ShownOf(Value::Text(fits))) ==
         std::string(254, 'a') + "\xC3\xA9");
  // Four bytes, of which one fits.
  const std::string four = std::string(255, 'a') + "\xF0\x9F\x98\x80";
  Expect(Text(ShownOf(Value::Text(four))) == std::string(255, 'a'));
}

void TestTheCutCountsTheSpacesLineBreaksBecame() {
  const std::string text = std::string(255, 'a') + "\r\nrest";
  Expect(Text(ShownOf(Value::Text(text))) == std::string(255, 'a') + " ");
  const std::string many(300, '\n');
  Expect(Text(ShownOf(Value::Text(many))) == std::string(256, ' '));
}

void TestTheSheetShowsEachKindOfCell() {
  Typed t;
  t.Put("A1", "");
  t.Put("A2", "007");
  t.Put("A3", "1e999");
  t.Put("A4", "=A2+1");
  t.Put("A5", "=\"line\nbreak\"");
  t.Put("A6", "=1/0");
  t.Put("A7", "  padded  ");
  t.Put("A8", "=A1");
  t.Put("A9", "two\r\nlines");
  Expect(Text(t.sheet().ShownAt(At("A1"))).empty());
  Expect(Text(t.sheet().ShownAt(At("A2"))) == "7");
  Expect(t.sheet().ShownAt(At("A2")).kind == ShownKind::kNumber);
  Expect(Text(t.sheet().ShownAt(At("A3"))) == "1e999");
  Expect(t.sheet().ShownAt(At("A3")).kind == ShownKind::kStart);
  Expect(Text(t.sheet().ShownAt(At("A4"))) == "8");
  Expect(t.sheet().ShownAt(At("A4")).kind == ShownKind::kNumber);
  Expect(Text(t.sheet().ShownAt(At("A5"))) == "line break");
  Expect(Text(t.sheet().ShownAt(At("A6"))) == "#DIV/0!");
  Expect(Text(t.sheet().ShownAt(At("A7"))) == "  padded  ");
  Expect(Text(t.sheet().ShownAt(At("A8"))) == "0");
  Expect(Text(t.sheet().ShownAt(At("A9"))) == "two lines");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestAnEmptyValueShowsNothingStartAligned();
  TestANumberShowsItsShortestDigitsAndIsANumberKind();
  TestAnErrorShowsItsCodeStartAligned();
  TestATextShowsItselfWithEachLineBreakAsOneSpace();
  TestATextOver256BytesIsCutThere();
  TestTheCutNeverSplitsACharacter();
  TestTheCutCountsTheSpacesLineBreaksBecame();
  TestTheSheetShowsEachKindOfCell();
  return check_status();
}
