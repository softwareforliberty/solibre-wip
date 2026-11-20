// Covers: display-core R14, R25, R31, scene-workers R16, R20, R43
// Covers: seat-helper-split R15, R21
//
// Where the core's files are, from the generated paths and the bundle's id.
#include "sys/locations.h"

#include <string>

#include "../../../support/check.h"

namespace {

using solibre::display::AppSocketPath;
using solibre::display::CoreFolder;
using solibre::display::DeviceSocket;
using solibre::display::FontFile;
using solibre::display::FrameTimesFile;
using solibre::display::HelperSocket;
using solibre::display::ProcessSocket;
using solibre::display::RuntimeFolder;
using solibre::display::SettingsFile;
using solibre::display::StartupFile;
using solibre::display::ThemeFile;
using solibre::display::WindowsFile;
using solibre::display::WorkersFolder;

void TestTheRuntimeFolderIsTheBundlesUnderTheMachineRuntime() {
  CHECK(RuntimeFolder() == "/virtual/runtime/machine/org.solibre.display");
}

void TestTheSocketIsInTheSeatFolder() {
  CHECK(HelperSocket() ==
        "/virtual/runtime/machine/org.solibre.display/seat/socket");
}

void TestTheDeviceHelperSocketIsInTheSeatFolder() {
  CHECK(DeviceSocket() ==
        "/virtual/runtime/machine/org.solibre.display/seat/devices");
}

void TestTheProcessHelperSocketIsInTheSeatFolder() {
  CHECK(ProcessSocket() ==
        "/virtual/runtime/machine/org.solibre.display/seat/processes");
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

void TestTheAppSocketIsInTheAppsFolder() {
  CHECK(AppSocketPath() ==
        "/virtual/runtime/machine/org.solibre.display/apps/socket");
}

void TestTheWorkersFolderHoldsTheReconnectSockets() {
  CHECK(WorkersFolder() ==
        "/virtual/runtime/machine/org.solibre.display/workers");
}

void TestTheWindowRecordIsInTheCoreFolder() {
  CHECK(WindowsFile() == "windows");
}

void TestTheStartupFileIsInTheMachineSettings() {
  CHECK(StartupFile() ==
        "/library/settings/machine/org.solibre.display/startup.kdl");
}

void TestAFontFileIsInItsBundle() {
  CHECK(FontFile("me.rsms.inter", "Inter.ttf") ==
        "/system/current/fonts/me.rsms.inter/Inter.ttf");
}

}  // namespace

int main() {
  TestTheRuntimeFolderIsTheBundlesUnderTheMachineRuntime();
  TestTheSocketIsInTheSeatFolder();
  TestTheDeviceHelperSocketIsInTheSeatFolder();
  TestTheProcessHelperSocketIsInTheSeatFolder();
  TestTheCoreFolderIsBesideTheSeatFolder();
  TestTheFrameTimesFileIsNamedInTheCoreFolder();
  TestTheThemeIsInTheBundleOfTheCurrentSystem();
  TestASettingsFileIsInTheMachineSettings();
  TestTheAppSocketIsInTheAppsFolder();
  TestTheWorkersFolderHoldsTheReconnectSockets();
  TestTheWindowRecordIsInTheCoreFolder();
  TestTheStartupFileIsInTheMachineSettings();
  TestAFontFileIsInItsBundle();
  return check_status();
}
