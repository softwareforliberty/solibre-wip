// Covers: display-core R17
//
// The theme's colour syntax: `#rrggbb` and `#rrggbbaa`, either case.
#include "drawing/colour.h"

#include "../../../../../tests/support/check.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Colour;
using solibre::display::ParseColour;

void TestSixDigitsAreOpaque() {
  CHECK(ParseColour("#102030") == (Colour{0x10, 0x20, 0x30, 255}));
}

void TestEightDigitsCarryAlpha() {
  CHECK(ParseColour("#10203040") == (Colour{0x10, 0x20, 0x30, 0x40}));
}

void TestDigitsOfEitherCase() {
  CHECK(ParseColour("#aBcDeF") == (Colour{0xab, 0xcd, 0xef, 255}));
}

void TestAnythingElseIsRejected() {
  for (const char *text :
       {"", "102030", "#12345", "#1234567", "#12345678a", "#12345g", "#+12345",
        "#-12345", "#12 456", "#1234567g"}) {
    CHECK(!ParseColour(text));
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestSixDigitsAreOpaque();
  TestEightDigitsCarryAlpha();
  TestDigitsOfEitherCase();
  TestAnythingElseIsRejected();
  return check_status();
}
