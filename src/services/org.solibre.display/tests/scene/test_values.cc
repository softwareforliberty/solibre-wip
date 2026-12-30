// Covers: toolkit-demo R10, Q2
//
// The scene's property values: the one decimal the spec defines, and the
// offsets, spacings, durations, colours and animated values built on it, each
// at and past its bounds.
#include "scene/values.h"

#include <cmath>
#include <string>
#include <variant>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are the spec's bounds and the cases' values.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::scene::AnimatedKind;
using solibre::display::scene::AnimatedValue;
using solibre::display::scene::ColourValue;
using solibre::display::scene::Offset;
using solibre::display::scene::OffsetPair;
using solibre::display::scene::ParseAnimated;
using solibre::display::scene::ParseColourValue;
using solibre::display::scene::ParseDecimal;
using solibre::display::scene::ParseDuration;
using solibre::display::scene::ParseOffset;
using solibre::display::scene::ParseSpacing;
using solibre::display::scene::Quantity;
using solibre::display::scene::Rgba;
using solibre::testing::Expect;

// Whether the decimal parses, to a value.
bool DecimalIs(const std::string &text, double want) {
  const auto got = ParseDecimal(text);
  return got.has_value() && *got == want;
}

void TestADecimalIsDigitsWithAnOptionalSignAndFraction() {
  Expect(DecimalIs("0", 0));
  Expect(DecimalIs("12", 12));
  Expect(DecimalIs("-0.5", -0.5));
  Expect(DecimalIs("12.34", 12.34));
  Expect(DecimalIs("007", 7));
  Expect(DecimalIs("-3", -3));
}

void TestADecimalHasNoPlusExponentSpaceNanInfOrEmptyPart() {
  for (const char *text : {"",    "-",   "+1",   "1e3", "1E3", "1 ",  " 1",
                           "nan", "inf", "-inf", ".5",  "5.",  "-.5", "1.2.3",
                           "--1", "1-",  "0x10", "1,5", "١٢",  "1.e2"}) {
    Expect(!ParseDecimal(text).has_value(), std::string("accepted ") + text);
  }
}

void TestADecimalOfMoreThan64BytesIsRefused() {
  Expect(ParseDecimal(std::string(64, '9')).has_value());
  Expect(!ParseDecimal(std::string(65, '9')).has_value());
  Expect(!ParseDecimal(std::string(65, '1')).has_value());
}

void TestAnOffsetIsUnitsOrAPercentage() {
  const auto units = ParseOffset("-8192");
  Expect(units.has_value() &&
         *units == Offset{.amount = -8192, .percent = false});
  const auto top = ParseOffset("8192");
  Expect(top.has_value() && *top == Offset{.amount = 8192, .percent = false});
  const auto half = ParseOffset("12.5");
  Expect(half.has_value() && *half == Offset{.amount = 12.5, .percent = false});
  const auto share = ParseOffset("-100%");
  Expect(share.has_value() &&
         *share == Offset{.amount = -100, .percent = true});
  const auto all = ParseOffset("100%");
  Expect(all.has_value() && *all == Offset{.amount = 100, .percent = true});
  const auto part = ParseOffset("0.5%");
  Expect(part.has_value() && *part == Offset{.amount = 0.5, .percent = true});
}

void TestAnOffsetPastItsBoundsOrMalformedIsRefused() {
  for (const char *text : {"8193", "-8192.01", "100.01%", "-101%", "%", "",
                           "5%%", "%5", "1 %", "1e2", "+1", "5 %", "auto"}) {
    Expect(!ParseOffset(text).has_value(), std::string("accepted ") + text);
  }
}

void TestASpacingIsANameOrZeroTo1000() {
  const auto name = ParseSpacing("scroll.bar-width");
  Expect(name.has_value() && name->IsName() &&
         name->name == "scroll.bar-width");
  const auto zero = ParseSpacing("0");
  Expect(zero.has_value() && !zero->IsName() && zero->number == 0);
  const auto top = ParseSpacing("1000");
  Expect(top.has_value() && *top == Quantity{.name = {}, .number = 1000});
  const auto part = ParseSpacing("2.5");
  Expect(part.has_value() && *part == Quantity{.name = {}, .number = 2.5});
  for (const char *text :
       {"1000.01", "-1", "", "Bar", "1x", ".5", "1e3", "a b", "a_b", "-a"}) {
    Expect(!ParseSpacing(text).has_value(), std::string("accepted ") + text);
  }
}

void TestADurationIsANameOrZeroTo10000() {
  const auto name = ParseDuration("motion.state");
  Expect(name.has_value() && name->IsName());
  const auto top = ParseDuration("10000");
  Expect(top.has_value() && *top == Quantity{.name = {}, .number = 10000});
  const auto zero = ParseDuration("0");
  Expect(zero.has_value() && *zero == Quantity{.name = {}, .number = 0});
  for (const char *text : {"10000.5", "-0.1", "", "120ms", "quick quick"}) {
    Expect(!ParseDuration(text).has_value(), std::string("accepted ") + text);
  }
}

void TestAColourIsHexOrAName() {
  Expect(ParseColourValue("#102030") ==
         ColourValue{
             .name = {},
             .rgba = Rgba{.red = 16, .green = 32, .blue = 48, .alpha = 255}});
  Expect(ParseColourValue("#10203040") ==
         ColourValue{
             .name = {},
             .rgba = Rgba{.red = 16, .green = 32, .blue = 48, .alpha = 64}});
  Expect(ParseColourValue("#ABCDEF") ==
         ColourValue{.name = {},
                     .rgba = Rgba{
                         .red = 171, .green = 205, .blue = 239, .alpha = 255}});
  Expect(ParseColourValue("card.fill") ==
         ColourValue{.name = "card.fill", .rgba = {}});
  Expect(ParseColourValue("") == ColourValue{.name = "", .rgba = {}});
}

void TestATextThatIsNotAHexColourIsKeptAsAName() {
  for (const char *text :
       {"#12345", "#1234567", "#12345g", "#1234567890", "#", "red"}) {
    const ColourValue colour = ParseColourValue(text);
    Expect(!colour.rgba.has_value() && colour.name == text);
  }
}

void TestAnAnimatedColourIsAColour() {
  const auto value = ParseAnimated(AnimatedKind::kColour, "#000000");
  Expect(value.has_value() && std::holds_alternative<ColourValue>(*value));
  Expect(ParseAnimated(AnimatedKind::kColour, "nonsense").has_value());
}

void TestAnAnimatedOpacityIsADecimalFrom0To255() {
  const auto top = ParseAnimated(AnimatedKind::kOpacity, "255");
  Expect(top.has_value() && std::get<double>(*top) == 255);
  const auto part = ParseAnimated(AnimatedKind::kOpacity, "12.5");
  Expect(part.has_value() && std::get<double>(*part) == 12.5);
  for (const char *text : {"255.1", "-1", "", "10%", "1e1"}) {
    Expect(!ParseAnimated(AnimatedKind::kOpacity, text).has_value(),
           std::string("accepted ") + text);
  }
}

void TestAnAnimatedOffsetIsTwoOffsetsWithOneSpace() {
  const auto both = ParseAnimated(AnimatedKind::kOffsets, "-8192 50%");
  Expect(both.has_value() &&
         std::get<OffsetPair>(*both) ==
             OffsetPair{.x = Offset{.amount = -8192, .percent = false},
                        .y = Offset{.amount = 50, .percent = true}});
  for (const char *text : {"1", "1  2", " 1 2", "1 2 ", "1 2 3", "1 200%",
                           "9000 1", "", " ", "1\t2"}) {
    Expect(!ParseAnimated(AnimatedKind::kOffsets, text).has_value(),
           std::string("accepted ") + text);
  }
}

void TestEveryNumberAParserGivesIsFinite() {
  for (const char *text : {"0", "-0", "8192", "-8192.0", "0.000000001"}) {
    const auto offset = ParseOffset(text);
    Expect(offset.has_value() && std::isfinite(offset->amount));
  }
}

// Covers: toolkit-demo R56: the app's text in a problem names the bytes a
// terminal could take for commands, and does not hold them.
void TestAProblemEscapesTheAppsControlBytes() {
  const auto newline = ParseDecimal("x\ndisplay-core: forged");
  Expect(!newline.has_value());
  Expect(newline.error() == "'x\\x0adisplay-core: forged' is not a decimal");
  const auto escape = ParseDecimal("\x1b]0;t\x7f");
  Expect(escape.error() == "'\\x1b]0;t\\x7f' is not a decimal");
  // A C1 control is two bytes in UTF-8.
  const auto c1 = ParseDecimal(
      "a\xc2\x9b"
      "b");
  Expect(c1.error() == "'a\\xc2\\x9bb' is not a decimal");
  // Printable text, UTF-8 included, is as it was.
  Expect(ParseDecimal("\xc3\xa9").error() == "'\xc3\xa9' is not a decimal");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestADecimalIsDigitsWithAnOptionalSignAndFraction();
  TestADecimalHasNoPlusExponentSpaceNanInfOrEmptyPart();
  TestADecimalOfMoreThan64BytesIsRefused();
  TestAnOffsetIsUnitsOrAPercentage();
  TestAnOffsetPastItsBoundsOrMalformedIsRefused();
  TestASpacingIsANameOrZeroTo1000();
  TestADurationIsANameOrZeroTo10000();
  TestAColourIsHexOrAName();
  TestATextThatIsNotAHexColourIsKeptAsAName();
  TestAnAnimatedColourIsAColour();
  TestAnAnimatedOpacityIsADecimalFrom0To255();
  TestAnAnimatedOffsetIsTwoOffsetsWithOneSpace();
  TestEveryNumberAParserGivesIsFinite();
  TestAProblemEscapesTheAppsControlBytes();
  return check_status();
}
