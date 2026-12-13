// Covers: config-server R24, R26, R27, R28, R33, R34, R35, R38, R40, R41, R42,
// R45, R48, R50
//
// Every line the server logs, as the spec's Messages gives it, and the rule
// that a client's text enters a line only once it meets its own rule.
#include "server/core/messages.h"

#include <cerrno>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "core/types.h"
#include "server/core/layout.h"
#include "server/core/ports.h"

// The ids, versions and seconds are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::Address;
using solibre::config::Layout;
using solibre::config::Scope;
using solibre::config::ScopeRoots;
namespace messages = solibre::config::messages;

const Layout kLayout(ScopeRoots{.edition = "/library/settings/editions/dev",
                                .machine = "/library/settings/machine"});
const std::string kFile =
    "/library/settings/editions/dev/org.example/2/settings.kdl";

Address Where(const std::string &app = "org.example",
              const std::string &name = "settings") {
  return Address{
      .scope = Scope::kEdition, .app = app, .version = 2, .name = name};
}

void TestEveryLineBeginsWithTheServersName() {
  CHECK(messages::NotA("/x", "folder", "x.broken-1")
            .starts_with("config-server: "));
  CHECK(messages::CannotCreate("/x", ENOENT).starts_with("config-server: "));
  CHECK(messages::Usage().starts_with("config-server: "));
  CHECK(messages::Fatal("x", ENOENT).starts_with("config-server: "));
}

void TestARepairLineNamesThePathAndWhereTheEntryWent() {
  CHECK(
      messages::Broken(kLayout, Where(), "1:2: bad", "settings.kdl.broken-1") ==
      "config-server: " + kFile +
          ": broken (1:2: bad); moved to settings.kdl.broken-1");
  CHECK(messages::NotA("/library/settings/machine/org.example", "folder",
                       "org.example.broken-1") ==
        "config-server: /library/settings/machine/org.example: not a folder; "
        "moved to org.example.broken-1");
  CHECK(messages::WrongOwner("/p", 0, 5, "p.broken-1") ==
        "config-server: /p: owned by 0:5; moved to p.broken-1");
  CHECK(messages::CannotReadOrReplace("/p", EACCES, "p.broken-1") ==
        "config-server: /p: cannot read or replace (Permission denied); "
        "moved to p.broken-1");
}

void TestAMigrationLineNamesTheVersionItCameFrom() {
  CHECK(messages::Migrated(kLayout, Where(), 1) ==
        "config-server: " + kFile + ": migrated from version 1");
  CHECK(messages::NoMigration(kLayout, Where(), 1) ==
        "config-server: " + kFile +
            ": no migration from version 1; using the defaults");
  CHECK(messages::MigrationFailed(kLayout, Where(), 1, "Rename", "a/b") ==
        "config-server: " + kFile +
            ": migration from version 1: Rename failed at a/b");
  CHECK(messages::CannotMigrate(kLayout, Where(), 1, "not UTF-8") ==
        "config-server: " + kFile +
            ": cannot migrate from version 1 (not UTF-8); using the "
            "defaults");
  CHECK(
      messages::CannotMigrate(kLayout, Where(), 3, messages::ErrorText(EIO)) ==
      "config-server: " + kFile +
          ": cannot migrate from version 3 (Input/output error); using "
          "the defaults");
}

void TestAnInvalidValueNamesItsKey() {
  CHECK(messages::InvalidValue(kLayout, Where(), "a/b") ==
        "config-server: " + kFile +
            ": a/b: invalid value; serving the default");
}

void TestASchemaConflictNamesTheAddress() {
  CHECK(messages::SchemaConflict(Where()) ==
        "config-server: org.example settings 2: schema conflict; the later "
        "client gets its own defaults");
}

void TestAFailedWriteOrReadNamesTheConfigFileAndTheRetry() {
  CHECK(messages::CannotWrite(kLayout, Where(), ENOSPC, 4) ==
        "config-server: cannot write " + kFile +
            ": No space left on device; retrying in 4 s");
  CHECK(messages::CannotRead(kLayout, Where(), EIO, 1) ==
        "config-server: cannot read " + kFile +
            ": Input/output error; retrying in 1 s");
}

void TestARefusalAndAnEndNameTheUid() {
  CHECK(messages::Refused(102, "org.solibre.display", "not-permitted") ==
        "config-server: uid 102: refused org.solibre.display: not-permitted");
  CHECK(messages::Ended(4242, "a message before hello") ==
        "config-server: uid 4242: ended the connection: a message before "
        "hello");
}

void TestTheUsageAndAnyOtherFatalLineAreTheSpecsTexts() {
  CHECK(messages::Usage() ==
        "config-server: usage: config-server <edition-id>");
  CHECK(messages::Fatal("event loop", ENOMEM) ==
        "config-server: event loop: Cannot allocate memory");
}

void TestTheSocketLineGivesTheReason() {
  CHECK(messages::CannotCreate("/s", EADDRINUSE) ==
        "config-server: cannot create /s: Address already in use");
}

const char *const kForged = "org.example\nconfig-server: forged";

void TestARefusalNeverWritesAnAppIdThatIsNotOne() {
  for (const std::string &bad :
       {std::string(kForged), std::string(""), std::string("Org.Example"),
        std::string("org"), std::string("org.ex ample")}) {
    CHECK(messages::Refused(102, bad, "invalid-name") ==
          "config-server: uid 102: refused an invalid app id: invalid-name");
  }
}

void TestALineAboutAnAddressNeverWritesAnAppIdThatIsNotOne() {
  const Address address = Where(kForged);
  CHECK(messages::SchemaConflict(address) ==
        "config-server: an invalid app id settings 2: schema conflict; the "
        "later client gets its own defaults");
  const std::string failed = messages::CannotWrite(kLayout, address, EIO, 1);
  CHECK(failed.find('\n') == std::string::npos);
  CHECK(failed.find("an invalid app id") != std::string::npos);
}

void TestAConfigNameThatIsNotOneIsNeverWrittenIntoALine() {
  const std::string conflict =
      messages::SchemaConflict(Where("org.example", "bad\nname"));
  CHECK(conflict.find('\n') == std::string::npos);
  CHECK(conflict.find("an invalid config name") != std::string::npos);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEveryLineBeginsWithTheServersName();
  TestARepairLineNamesThePathAndWhereTheEntryWent();
  TestAMigrationLineNamesTheVersionItCameFrom();
  TestAnInvalidValueNamesItsKey();
  TestASchemaConflictNamesTheAddress();
  TestAFailedWriteOrReadNamesTheConfigFileAndTheRetry();
  TestARefusalAndAnEndNameTheUid();
  TestTheUsageAndAnyOtherFatalLineAreTheSpecsTexts();
  TestTheSocketLineGivesTheReason();
  TestARefusalNeverWritesAnAppIdThatIsNotOne();
  TestALineAboutAnAddressNeverWritesAnAppIdThatIsNotOne();
  TestAConfigNameThatIsNotOneIsNeverWrittenIntoALine();
  return check_status();
}
