// Covers: config-service R19, R22, R24, R33
//
// The one place the layout is spelt: the names of a config's folders and file,
// their absolute paths, and the staging names, none of which is a valid name
// at its own level.
#include "service/core/layout.h"

#include <optional>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "core/names.h"
#include "core/types.h"
#include "service/core/aside.h"
#include "service/core/ports.h"

// The versions are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::Address;
using solibre::config::AsideName;
using solibre::config::ConfigNameOfFile;
using solibre::config::IsAppId;
using solibre::config::Layout;
using solibre::config::Scope;
using solibre::config::ScopeRoots;
using solibre::config::VersionOfFolder;

Layout MakeLayout() {
  return Layout(ScopeRoots{.edition = "/library/settings/editions/dev",
                           .machine = "/library/settings/machine"});
}

Address Where(Scope scope) {
  return Address{
      .scope = scope, .app = "org.example", .version = 2, .name = "settings"};
}

void TestEachScopeHasItsRoot() {
  const Layout layout = MakeLayout();
  CHECK(layout.Root(Scope::kEdition) == "/library/settings/editions/dev");
  CHECK(layout.Root(Scope::kMachine) == "/library/settings/machine");
}

void TestAnAddressIsFoldedByAppThenVersionThenFile() {
  const Layout layout = MakeLayout();
  const Address address = Where(Scope::kEdition);
  CHECK(layout.AppPath(address) ==
        "/library/settings/editions/dev/org.example");
  CHECK(layout.VersionPath(address) ==
        "/library/settings/editions/dev/org.example/2");
  CHECK(layout.FilePath(address) ==
        "/library/settings/editions/dev/org.example/2/settings.kdl");
  CHECK(layout.FilePath(Where(Scope::kMachine)) ==
        "/library/settings/machine/org.example/2/settings.kdl");
}

void TestTheNamesAreTheOnesEachLevelHolds() {
  CHECK(Layout::VersionFolder(2) == "2");
  CHECK(Layout::VersionFolder(65535) == "65535");
  CHECK(Layout::FileName("settings") == "settings.kdl");
}

void TestTheStagingNamesAreTheDesignsOwn() {
  CHECK(Layout::StagingFile("settings") == "settings.kdl.new");
  CHECK(Layout::StagingFolder("org.example") == "org.example.Copy");
  CHECK(Layout::StagingFolder("2") == "2.Copy");
}

void TestAVersionFolderNameIsADecimalFrom1To65535WithoutLeadingZeros() {
  CHECK(VersionOfFolder("1") == 1);
  CHECK(VersionOfFolder("10") == 10);
  CHECK(VersionOfFolder("65535") == 65535);
  for (const char *invalid : {"", "0", "01", "65536", "100000", "-1", "+1",
                              "1a", "a1", "1.", "1 ", "2.Copy", "0x10"}) {
    CHECK(!VersionOfFolder(invalid).has_value());
  }
}

void TestAFileNameIsAConfigNameAndKdl() {
  CHECK(ConfigNameOfFile("settings.kdl") == "settings");
  CHECK(ConfigNameOfFile("app-settings-2.kdl") == "app-settings-2");
  for (const char *invalid :
       {"", ".kdl", "settings", "settings.kdl.new", "Settings.kdl", "a.kdl.kdl",
        "-a.kdl", "a-.kdl", "a_b.kdl", "settings.KDL",
        "settings.kdl.broken-20261115T101010Z"}) {
    CHECK(!ConfigNameOfFile(invalid).has_value());
  }
}

// A staging file lives in a version folder and a staging folder in a scope
// root or an app folder, so each is checked at its own level only: the staging
// file `org.example.kdl.new` would be an app id, but no scope root holds it.
void TestNoStagingNameIsValidAtItsOwnLevel() {
  CHECK(!IsAppId(Layout::StagingFolder("org.example")));
  CHECK(!VersionOfFolder(Layout::StagingFolder("2")).has_value());
  CHECK(!ConfigNameOfFile(Layout::StagingFile("settings")).has_value());
  CHECK(!ConfigNameOfFile(Layout::StagingFolder("settings")).has_value());
}

void TestNoMovedAsideNameIsValidAtItsOwnLevel() {
  CHECK(!IsAppId(AsideName("org.example", 1700000000, {})));
  CHECK(!VersionOfFolder(AsideName("2", 1700000000, {})).has_value());
  CHECK(
      !ConfigNameOfFile(AsideName("settings.kdl", 1700000000, {})).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEachScopeHasItsRoot();
  TestAnAddressIsFoldedByAppThenVersionThenFile();
  TestTheNamesAreTheOnesEachLevelHolds();
  TestTheStagingNamesAreTheDesignsOwn();
  TestAVersionFolderNameIsADecimalFrom1To65535WithoutLeadingZeros();
  TestAFileNameIsAConfigNameAndKdl();
  TestNoStagingNameIsValidAtItsOwnLevel();
  TestNoMovedAsideNameIsValidAtItsOwnLevel();
  return check_status();
}
