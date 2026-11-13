// Covers: display-core R14, R25, R31
//
// Where the core's files are, from the generated paths and the bundle's id.
#include "sys/locations.h"

#include <string>

#include "../../../support/check.h"

namespace {

using solibre::display::CoreFolder;
using solibre::display::FontFile;
using solibre::display::FrameTimesFile;
using solibre::display::HelperSocket;
using solibre::display::RuntimeFolder;
using solibre::display::SettingsFile;
using solibre::display::ThemeFile;

void TestTheRuntimeFolderIsTheBundlesUnderTheMachineRuntime() {
  CHECK(RuntimeFolder() == "/virtual/runtime/machine/org.solibre.display");
}

void TestTheSocketIsInTheSeatFolder() {
  CHECK(HelperSocket() ==
        "/virtual/runtime/machine/org.solibre.display/seat/socket");
}

void TestTheCoreFolderIsBesideTheSeatFolder() {
  CHECK(CoreFolder() == "/virtual/runtime/machine/org.solibre.display/core");
}

void TestTheFrameTimesFileIsNamedInTheCoreFolder() {
  CHECK(FrameTimesFile() == "frame-times");
}

void TestTheThemeIsInTheBundleOfTheCurrentSystem() {
  CHECK(ThemeFile() ==
        "/system/current/services/org.solibre.display/themes/solibre.kdl");
}

void TestASettingsFileIsInTheMachineSettings() {
  CHECK(SettingsFile("display.kdl") ==
        "/library/settings/machine/org.solibre.display/display.kdl");
}

void TestAFontFileIsInItsBundle() {
  CHECK(FontFile("me.rsms.inter", "Inter.ttf") ==
        "/system/current/fonts/me.rsms.inter/Inter.ttf");
}

}  // namespace

int main() {
  TestTheRuntimeFolderIsTheBundlesUnderTheMachineRuntime();
  TestTheSocketIsInTheSeatFolder();
  TestTheCoreFolderIsBesideTheSeatFolder();
  TestTheFrameTimesFileIsNamedInTheCoreFolder();
  TestTheThemeIsInTheBundleOfTheCurrentSystem();
  TestASettingsFileIsInTheMachineSettings();
  TestAFontFileIsInItsBundle();
  return check_status();
}
