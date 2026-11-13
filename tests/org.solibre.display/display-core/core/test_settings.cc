// Covers: display-core R14, R25
//
// The two machine settings files: their defaults, their values, and what
// makes a file invalid.
#include "core/settings.h"

#include <optional>
#include <string>

#include "../../../support/check.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::DisplayRead;
using solibre::display::KeyboardRead;
using solibre::display::ReadDisplaySettings;
using solibre::display::ReadKeyboardSettings;

void TestAMissingKeyboardFileGivesTheDefaultsAndNoProblem() {
  const KeyboardRead read = ReadKeyboardSettings(std::nullopt);
  CHECK(!read.problem);
  CHECK(read.settings.rules == "evdev");
  CHECK(read.settings.model == "pc105");
  CHECK(read.settings.layout == "us");
  CHECK(read.settings.variant.empty());
  CHECK(read.settings.options.empty());
}

void TestKeyboardPropertiesReplaceTheirDefaultsOnly() {
  const KeyboardRead read = ReadKeyboardSettings("keyboard layout=\"gb\"\n");
  CHECK(!read.problem);
  CHECK(read.settings.layout == "gb");
  CHECK(read.settings.rules == "evdev");
  CHECK(read.settings.model == "pc105");
}

void TestEveryKeyboardPropertyIsRead() {
  const KeyboardRead read = ReadKeyboardSettings(
      "keyboard rules=\"r\" model=\"m\" layout=\"l\" variant=\"v\" "
      "options=\"o\"");
  CHECK(!read.problem);
  CHECK(read.settings.rules == "r");
  CHECK(read.settings.model == "m");
  CHECK(read.settings.layout == "l");
  CHECK(read.settings.variant == "v");
  CHECK(read.settings.options == "o");
}

void TestAKeyboardNodeWithNoPropertiesGivesTheDefaults() {
  const KeyboardRead read = ReadKeyboardSettings("keyboard\n");
  CHECK(!read.problem);
  CHECK(read.settings.layout == "us");
}

void TestAnInvalidKeyboardFileGivesAProblemAndTheDefaults() {
  for (const char *text :
       {"", "keyboard\nkeyboard\n", R"(other layout="gb")", R"(keyboard "x")",
        R"(keyboard layout="gb" { })", R"(keyboard layout="gb" lang="x")",
        "keyboard layout=1", "keyboard layout=#true", "(t)keyboard",
        R"x(keyboard layout=(t)"gb")x"}) {
    const KeyboardRead read = ReadKeyboardSettings(text);
    CHECK(read.problem == "invalid settings");
    CHECK(read.settings.layout == "us");
    CHECK(read.settings.rules == "evdev");
  }
}

void TestAnInvalidFileDoesNotKeepItsValidProperties() {
  const KeyboardRead read =
      ReadKeyboardSettings(R"(keyboard layout="gb" model=1)");
  CHECK(read.problem == "invalid settings");
  CHECK(read.settings.layout == "us");
}

void TestAKeyboardFileThatDoesNotParseGivesTheParsersMessage() {
  const KeyboardRead read = ReadKeyboardSettings("keyboard layout=\n");
  CHECK(read.problem.has_value());
  CHECK(read.problem != "invalid settings");
  CHECK(read.settings.layout == "us");
}

void TestAMissingDisplayFileGivesScaleOne() {
  const DisplayRead read = ReadDisplaySettings(std::nullopt);
  CHECK(!read.problem);
  CHECK(read.scale == 1);
}

void TestTheScaleIsAnIntegerOrADecimalFromOneToFour() {
  CHECK(ReadDisplaySettings("display scale=2").scale == 2);
  CHECK(ReadDisplaySettings("display scale=1.5").scale == 1.5);
  CHECK(ReadDisplaySettings("display scale=1").scale == 1);
  CHECK(ReadDisplaySettings("display scale=4").scale == 4);
  CHECK(ReadDisplaySettings("display scale=4.0").scale == 4);
  CHECK(!ReadDisplaySettings("display scale=2.25").problem);
  CHECK(ReadDisplaySettings("display scale=2.25").scale == 2.25);
}

void TestADisplayNodeWithNoScaleGivesScaleOne() {
  const DisplayRead read = ReadDisplaySettings("display\n");
  CHECK(!read.problem);
  CHECK(read.scale == 1);
}

void TestAScaleOutOfRangeIsInvalidAndGivesScaleOne() {
  for (const char *text :
       {"display scale=0.99", "display scale=4.01", "display scale=0",
        "display scale=-2", "display scale=\"2\"", "display scale=#true",
        "display scale=#nan", "display scale=#inf", "display zoom=2",
        "display scale=2 zoom=2", "display 2", "display scale=2 { }",
        "keyboard scale=2", "", "display scale=2\ndisplay scale=3",
        "display scale=(t)2"}) {
    const DisplayRead read = ReadDisplaySettings(text);
    CHECK(read.problem == "invalid settings");
    CHECK(read.scale == 1);
  }
}

void TestADisplayFileThatDoesNotParseGivesTheParsersMessage() {
  const DisplayRead read = ReadDisplaySettings("display scale=\n");
  CHECK(read.problem.has_value());
  CHECK(read.problem != "invalid settings");
  CHECK(read.scale == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAMissingKeyboardFileGivesTheDefaultsAndNoProblem();
  TestKeyboardPropertiesReplaceTheirDefaultsOnly();
  TestEveryKeyboardPropertyIsRead();
  TestAKeyboardNodeWithNoPropertiesGivesTheDefaults();
  TestAnInvalidKeyboardFileGivesAProblemAndTheDefaults();
  TestAnInvalidFileDoesNotKeepItsValidProperties();
  TestAKeyboardFileThatDoesNotParseGivesTheParsersMessage();
  TestAMissingDisplayFileGivesScaleOne();
  TestTheScaleIsAnIntegerOrADecimalFromOneToFour();
  TestADisplayNodeWithNoScaleGivesScaleOne();
  TestAScaleOutOfRangeIsInvalidAndGivesScaleOne();
  TestADisplayFileThatDoesNotParseGivesTheParsersMessage();
  return check_status();
}
