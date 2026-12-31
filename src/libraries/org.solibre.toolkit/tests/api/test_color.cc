// Covers: image-editor R9
//
// A hex color: parsing it with or without its hash, in either case, and
// printing it.
#include <solibre/toolkit/color.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::Color;
using solibre::toolkit::Error;

void TestAHexColorParsesWithOrWithoutItsHashInEitherCase() {
  Expect(Color::Parse("#ff8000") == Color{255, 128, 0});
  Expect(Color::Parse("FF8000") == Color{255, 128, 0});
  Expect(Color::Parse("#AbCdEf") == Color{0xab, 0xcd, 0xef});
  Expect(Color::Parse("000000") == Color{});
}

void TestAnyOtherTextIsRefused() {
  for (const char *text : {"", "#", "#fff", "#ff80000", "ff80zz", "##ff8000",
                           " ff8000", "ff8000 ", "#ff 800", "rgb(1,2,3)"}) {
    const auto parsed = Color::Parse(text);
    Expect(!parsed.has_value() && parsed.error() == Error::kColorInvalid);
  }
}

void TestAColorPrintsAsLowercaseHex() {
  Expect(Color{255, 128, 0}.Hex() == "#ff8000");
  Expect(Color{}.Hex() == "#000000");
  Expect(Color{1, 2, 255}.Hex() == "#0102ff");
  Expect(Color::Parse(Color{9, 99, 199}.Hex()) == Color{9, 99, 199});
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAHexColorParsesWithOrWithoutItsHashInEitherCase();
  TestAnyOtherTextIsRefused();
  TestAColorPrintsAsLowercaseHex();
  return check_status();
}
