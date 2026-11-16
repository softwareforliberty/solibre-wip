// Covers: config-server R21, R25, R37, R38, R39, R48
//
// The registry of open configs against fake files, watches and log: when a
// change is written, what other clients are told, a client whose schema
// differs, the keys a write rejects, and the limits on opens and values.
#include "server/core/configs.h"

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include "../../../support/check.h"
#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"
#include "fakes.h"
#include "server/core/entry.h"
#include "server/core/ports.h"

// The times and limits are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::Address;
using solibre::config::Base;
using solibre::config::CapClass;
using solibre::config::ClientRef;
using solibre::config::Kind;
using solibre::config::Notice;
using solibre::config::OpenProblem;
using solibre::config::PathValue;
using solibre::config::SchemaTree;
using solibre::config::Value;
using solibre::config::WriteProblem;

constexpr ClientRef kA{.conn = 1, .handle = 1};
constexpr ClientRef kB{.conn = 2, .handle = 1};
constexpr ClientRef kC{.conn = 3, .handle = 1};

using solibre::config::testing::KeyEntry;

SchemaTree Tree() { return solibre::config::testing::SettingsTree(); }
SchemaTree Wider() { return solibre::config::testing::WiderSettingsTree(); }

Address Where(const std::string &name = "settings",
              const std::string &app = "org.example") {
  return solibre::config::testing::SettingsAddress(name, app);
}

using Rig = solibre::config::testing::ConfigsRig;
using solibre::config::testing::Path;

bool Has(const std::string &text, const std::string &part) {
  return text.find(part) != std::string::npos;
}

void TestAnOpenOfAMissingFileWritesItAtOnce() {
  Rig rig;
  rig.Open(kA);
  CHECK(rig.files.writes == 1);
  CHECK(Has(rig.Text(), "config schema=2"));
  CHECK(!rig.configs.NextDue().has_value());
}

void TestAnOpenGivesTheClientTheValuesAndWatchesTheConfig() {
  Rig rig;
  const auto values = rig.Open(kA);
  CHECK(values == solibre::config::Defaults(Tree()));
  CHECK(rig.watches.watched.contains(Where()));
}

void TestAChangeIsWrittenOneSecondAfterItsFirst() {
  Rig rig;
  rig.Open(kA);
  rig.Write(kA, {Path("a", Value::String("w"))}, 5000);
  CHECK(rig.configs.NextDue() == 6000.0);
  CHECK(rig.Tick(5999).empty());
  CHECK(rig.files.writes == 1);
  CHECK(Has(rig.Text(), "a \"x\""));
  rig.Tick(6000);
  CHECK(rig.files.writes == 2);
  CHECK(Has(rig.Text(), "a \"w\""));
  CHECK(!rig.configs.NextDue().has_value());
}

void TestLaterChangesJoinTheWriteTheFirstStarted() {
  Rig rig;
  rig.Open(kA);
  rig.Write(kA, {Path("a", Value::String("one"))}, 1000);
  rig.Write(kA, {Path("n", Value::Int(7))}, 1900);
  CHECK(rig.configs.NextDue() == 2000.0);
  rig.Tick(2000);
  CHECK(rig.files.writes == 2);
  CHECK(Has(rig.Text(), "a \"one\""));
  CHECK(Has(rig.Text(), "n 7"));
}

void TestAFileIsWrittenAtMostOnceASecond() {
  Rig rig;
  rig.Open(kA);
  rig.Write(kA, {Path("a", Value::String("one"))}, 1000);
  rig.Tick(2000);
  rig.Write(kA, {Path("a", Value::String("two"))}, 2100);
  rig.Tick(2500);
  rig.Tick(3099);
  CHECK(rig.files.writes == 2);
  rig.Tick(3100);
  CHECK(rig.files.writes == 3);
}

void TestAChangeWrittenByTheDebounceNeedsNoWriteWhenTheClientCloses() {
  Rig rig;
  rig.Open(kA);
  rig.Write(kA, {Path("a", Value::String("one"))}, 0);
  rig.Tick(1000);
  CHECK(rig.Close(kA, 1010).empty());
  CHECK(rig.files.writes == 2);
  CHECK(rig.configs.EntryCount() == 0);
}

void TestACloseWritesUnwrittenChangesAtOnceHoweverRecentTheLastWrite() {
  Rig rig;
  rig.Open(kA);
  rig.Write(kA, {Path("a", Value::String("one"))}, 0);
  rig.Tick(1000);
  rig.Write(kA, {Path("a", Value::String("two"))}, 1001);
  rig.Close(kA, 1002);
  CHECK(rig.files.writes == 3);
  CHECK(Has(rig.Text(), "a \"two\""));
  CHECK(rig.configs.EntryCount() == 0);
  CHECK(!rig.watches.watched.contains(Where()));
}

void TestAnEndedConnectionWritesEveryConfigItHeld() {
  Rig rig;
  rig.Open(kA, Tree(), Where("one"));
  rig.Open(ClientRef{.conn = 1, .handle = 2}, Tree(), Where("two"));
  rig.Write(kA, {Path("a", Value::String("p"))}, 0);
  rig.Write(ClientRef{.conn = 1, .handle = 2}, {Path("a", Value::String("q"))},
            0);
  const int before = rig.files.writes;
  rig.CloseAll(1, 10);
  CHECK(rig.files.writes == before + 2);
  CHECK(rig.configs.OpenOn(1) == 0);
  CHECK(rig.configs.EntryCount() == 0);
}

void TestAConfigIsKeptWhileAClientHasItEvenWhenClean() {
  Rig rig;
  rig.Open(kA);
  rig.Tick(100000);
  CHECK(rig.configs.EntryCount() == 1);
  rig.Close(kA, 100001);
  CHECK(rig.configs.EntryCount() == 0);
}

void TestAKeyTheFileLacksIsAddedWithinTheDebounceNotAtOnce() {
  Rig rig;
  rig.files.Edit(Where(), "config schema=2 {\n a \"here\"\n}\n");
  rig.Open(kA, Tree(), Where(), 100);
  CHECK(rig.files.writes == 0);
  CHECK(rig.configs.NextDue() == 1100.0);
  rig.Tick(1100);
  CHECK(Has(rig.Text(), "a \"here\""));
  CHECK(Has(rig.Text(), "n 1"));
  CHECK(Has(rig.Text(), "b #true"));
}

void TestAnOtherClientIsToldOfAWriteOnceAndTheWriterNot() {
  Rig rig;
  rig.Open(kA);
  rig.Open(kB);
  const std::vector<Notice> notices = rig.Write(
      kA, {Path("a", Value::String("new")), Path("n", Value::Int(4))}, 10);
  CHECK(notices.size() == 1);
  CHECK(notices[0].to == kB);
  CHECK(notices[0].changed.size() == 2);
  CHECK(notices[0].changed[0] == Path("a", Value::String("new")));
  CHECK(notices[0].changed[1] == Path("n", Value::Int(4)));
}

void TestEveryOtherClientGetsItsOwnNotice() {
  Rig rig;
  rig.Open(kA);
  rig.Open(kB);
  rig.Open(kC);
  const std::vector<Notice> notices =
      rig.Write(kB, {Path("a", Value::String("z"))}, 10);
  CHECK(notices.size() == 2);
  CHECK(notices[0].to == kA);
  CHECK(notices[1].to == kC);
}

void TestALaterWriteOfAKeyWinsAndEachWriteThatChangedGivesNotices() {
  Rig rig;
  rig.Open(kA);
  rig.Open(kB);
  CHECK(rig.Write(kA, {Path("a", Value::String("first"))}, 10).size() == 1);
  CHECK(rig.Write(kB, {Path("a", Value::String("second"))}, 11).size() == 1);
  rig.Tick(1011);
  CHECK(Has(rig.Text(), "a \"second\""));
  CHECK(!Has(rig.Text(), "first"));
}

void TestAWriteThatChangesNothingTellsNoOne() {
  Rig rig;
  rig.Open(kA);
  rig.Open(kB);
  CHECK(rig.Write(kA, {Path("a", Value::String("x"))}, 10).empty());
}

void TestAClientOfADifferentSchemaGetsItsOwnDefaultsAndALogLine() {
  Rig rig;
  rig.Open(kA);
  rig.Write(kA, {Path("a", Value::String("kept"))}, 0);
  const auto values = rig.Open(kB, Wider());
  CHECK(values == solibre::config::Defaults(Wider()));
  CHECK(rig.log.lines.size() == 1);
  CHECK(rig.log.lines[0] ==
        "config-server: org.example settings 2: schema conflict; the later "
        "client gets its own defaults");
}

void TestAConflictingClientsWritesAreAcknowledgedAndNeitherStoredNorSent() {
  Rig rig;
  rig.Open(kA);
  rig.Open(kB, Wider());
  rig.Open(kC);
  const auto written =
      rig.configs.Write(kB, {Path("a", Value::String("lost"))}, 10);
  CHECK(written.has_value());
  CHECK(written->rejected.empty());
  CHECK(written->notices.empty());
  CHECK(!rig.configs.NextDue().has_value());
  // And the others' writes never reach it.
  const std::vector<Notice> notices =
      rig.Write(kA, {Path("a", Value::String("seen"))}, 20);
  CHECK(notices.size() == 1);
  CHECK(notices[0].to == kC);
}

void TestAConflictingClientsWriteIsCheckedAgainstItsOwnSchema() {
  Rig rig;
  rig.Open(kA);
  rig.Open(kB, Wider());
  // `extra` is in B's schema and not the config's: acknowledged.
  CHECK(
      rig.configs.Write(kB, {Path("extra", Value::Bool(true))}, 0).has_value());
  // A path in neither schema ends the connection.
  const auto unknown =
      rig.configs.Write(kB, {Path("nope", Value::Bool(true))}, 0);
  CHECK(!unknown.has_value());
  CHECK(unknown.error() == WriteProblem::kUnknownKey);
  // `extra` is unknown to a client of the config's own schema.
  const auto other =
      rig.configs.Write(kA, {Path("extra", Value::Bool(true))}, 0);
  CHECK(!other.has_value());
  CHECK(other.error() == WriteProblem::kUnknownKey);
}

void TestTheSchemaIsSetAfreshOnlyOnceNoSharerHoldsItAndItsChangesAreWritten() {
  Rig rig;
  rig.Open(kA);
  // A sharer holds it: the other schema is in conflict.
  rig.Open(kB, Wider());
  CHECK(rig.log.lines.size() == 1);
  // The sharer closes, its changes written; the config stays for the client
  // in conflict, and the next open with another schema sets it afresh.
  rig.Close(kA, 10);
  rig.log.lines.clear();
  const auto values = rig.Open(kC, Wider());
  CHECK(values == solibre::config::Defaults(Wider()));
  CHECK(rig.log.lines.empty());
}

void TestTheSchemaIsNotSetAfreshWhileChangesAreUnwritten() {
  Rig rig;
  rig.Open(kA);
  rig.Write(kA, {Path("a", Value::String("pending"))}, 0);
  rig.files.write_error = 28;
  rig.Close(kA, 1);
  // Nothing is written, the client left, and an open of another shape finds
  // the changes still there, so it is in conflict.
  rig.Open(kB, Wider());
  CHECK(rig.log.Count("schema conflict") == 1);
}

void TestARejectedKeyGivesTheServersValueAndTheOthersApply() {
  Rig rig;
  rig.Open(kA);
  rig.Open(kB);
  const auto written = rig.configs.Write(
      kA, {Path("n", Value::Int(11)), Path("a", Value::String("ok"))}, 0);
  CHECK(written.has_value());
  CHECK(written->rejected.size() == 1);
  CHECK(written->rejected[0] == Path("n", Value::Int(1)));
  CHECK(written->notices.size() == 1);
  CHECK(written->notices[0].changed.size() == 1);
  CHECK(written->notices[0].changed[0] == Path("a", Value::String("ok")));
}

void TestAKeyNamedMoreThanOnceInAWriteCountsOnceWithItsLastValue() {
  Rig rig;
  rig.Open(kA);
  rig.Open(kB);
  // The first value of n is out of range, and the last is not.
  const auto fixed = rig.configs.Write(
      kA,
      {Path("n", Value::Int(11)), Path("a", Value::String("ok")),
       Path("n", Value::Int(5))},
      0);
  CHECK(fixed.has_value());
  CHECK(fixed->rejected.empty());
  CHECK(fixed->notices.size() == 1);
  CHECK(fixed->notices[0].changed.size() == 2);
  // The last value of n is out of range: one rejected entry, not three.
  const auto bad =
      rig.configs.Write(kA,
                        {Path("n", Value::Int(5)), Path("n", Value::Int(11)),
                         Path("n", Value::Int(12))},
                        0);
  CHECK(bad.has_value());
  CHECK(bad->rejected.size() == 1);
  CHECK(bad->rejected[0] == Path("n", Value::Int(5)));
}

void TestAWriteOfAKeyOfTheWrongKindIsRejected() {
  Rig rig;
  rig.Open(kA);
  const auto written =
      rig.configs.Write(kA, {Path("n", Value::String("text"))}, 0);
  CHECK(written.has_value());
  CHECK(written->rejected.size() == 1);
}

void TestAnUnknownKeyRefusesTheWholeWriteAndAppliesNothing() {
  Rig rig;
  rig.Open(kA);
  const auto written = rig.configs.Write(
      kA, {Path("a", Value::String("no")), Path("nope", Value::Int(1))}, 0);
  CHECK(!written.has_value());
  CHECK(written.error() == WriteProblem::kUnknownKey);
  CHECK(!rig.configs.NextDue().has_value());
}

void TestAWritePastTheValuesLimitIsRefusedWholeAndAppliesNothing() {
  Rig rig;
  SchemaTree tree;
  tree.version = 2;
  std::vector<PathValue> keys;
  for (int i = 0; i < 9; ++i) {
    const std::string name = "k" + std::to_string(i);
    tree.Add(KeyEntry(name, Kind{Base::kString, false}, Value::String(""), 0));
    keys.push_back(Path(name, Value::String(std::string(3800, 'v'))));
  }
  rig.Open(kA, tree);
  const auto written = rig.configs.Write(kA, keys, 0);
  CHECK(!written.has_value());
  CHECK(written.error() == WriteProblem::kValuesTooLarge);
  CHECK(!rig.configs.NextDue().has_value());
  // Eight of them fit.
  keys.pop_back();
  CHECK(rig.configs.Write(kA, keys, 0).has_value());
}

void TestAnAppIdWith64ClientsRefusesAnotherAndOtherAppIdsDoNot() {
  Rig rig;
  for (std::uint32_t i = 1; i <= 64; ++i) {
    const auto opened =
        rig.configs.Open(ClientRef{.conn = i, .handle = 1}, CapClass::kApp,
                         Where("c" + std::to_string(i)), Tree(), 0);
    CHECK(opened.has_value());
  }
  const auto refused =
      rig.configs.Open(ClientRef{.conn = 65, .handle = 1}, CapClass::kApp,
                       Where("c65"), Tree(), 0);
  CHECK(!refused.has_value());
  CHECK(refused.error() == OpenProblem::kTooManyForApp);
  CHECK(rig.configs
            .Open(ClientRef{.conn = 65, .handle = 1}, CapClass::kApp,
                  Where("c65", "org.other"), Tree(), 0)
            .has_value());
  // A client already counted shares a config without being counted twice
  // more than the limit says: closing one makes room.
  CHECK(rig.Close(ClientRef{.conn = 1, .handle = 1}, 1).empty());
  CHECK(rig.configs
            .Open(ClientRef{.conn = 66, .handle = 1}, CapClass::kApp,
                  Where("c66"), Tree(), 2)
            .has_value());
}

void TestAConnectionsOpenConfigsAreCounted() {
  Rig rig;
  CHECK(rig.configs.OpenOn(1) == 0);
  rig.Open(kA, Tree(), Where("one"));
  rig.Open(ClientRef{.conn = 1, .handle = 2}, Tree(), Where("two"));
  rig.Open(kB, Tree(), Where("one"));
  CHECK(rig.configs.OpenOn(1) == 2);
  CHECK(rig.configs.OpenOn(2) == 1);
  CHECK(rig.configs.Holds(kA));
  CHECK(!rig.configs.Holds(ClientRef{.conn = 1, .handle = 3}));
  rig.Close(kA, 0);
  CHECK(rig.configs.OpenOn(1) == 1);
  CHECK(!rig.configs.Holds(kA));
}

void TestANewNameIsRefusedWhen64AreStoredButAStoredOneOpens() {
  Rig rig;
  for (int i = 0; i < 64; ++i) {
    rig.files.stored_names.push_back("n" + std::to_string(i));
  }
  const auto refused =
      rig.configs.Open(kA, CapClass::kApp, Where("fresh"), Tree(), 0);
  CHECK(!refused.has_value());
  CHECK(refused.error() == OpenProblem::kTooManyNames);
  CHECK(
      rig.configs.Open(kA, CapClass::kApp, Where("n7"), Tree(), 0).has_value());
}

void TestOnly63NamesStoredStillOpensANewOne() {
  Rig rig;
  for (int i = 0; i < 63; ++i) {
    rig.files.stored_names.push_back("n" + std::to_string(i));
  }
  CHECK(rig.configs.Open(kA, CapClass::kApp, Where("fresh"), Tree(), 0)
            .has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnOpenOfAMissingFileWritesItAtOnce();
  TestAnOpenGivesTheClientTheValuesAndWatchesTheConfig();
  TestAChangeIsWrittenOneSecondAfterItsFirst();
  TestLaterChangesJoinTheWriteTheFirstStarted();
  TestAFileIsWrittenAtMostOnceASecond();
  TestAChangeWrittenByTheDebounceNeedsNoWriteWhenTheClientCloses();
  TestACloseWritesUnwrittenChangesAtOnceHoweverRecentTheLastWrite();
  TestAnEndedConnectionWritesEveryConfigItHeld();
  TestAConfigIsKeptWhileAClientHasItEvenWhenClean();
  TestAKeyTheFileLacksIsAddedWithinTheDebounceNotAtOnce();
  TestAnOtherClientIsToldOfAWriteOnceAndTheWriterNot();
  TestEveryOtherClientGetsItsOwnNotice();
  TestALaterWriteOfAKeyWinsAndEachWriteThatChangedGivesNotices();
  TestAWriteThatChangesNothingTellsNoOne();
  TestAClientOfADifferentSchemaGetsItsOwnDefaultsAndALogLine();
  TestAConflictingClientsWritesAreAcknowledgedAndNeitherStoredNorSent();
  TestAConflictingClientsWriteIsCheckedAgainstItsOwnSchema();
  TestTheSchemaIsSetAfreshOnlyOnceNoSharerHoldsItAndItsChangesAreWritten();
  TestTheSchemaIsNotSetAfreshWhileChangesAreUnwritten();
  TestARejectedKeyGivesTheServersValueAndTheOthersApply();
  TestAKeyNamedMoreThanOnceInAWriteCountsOnceWithItsLastValue();
  TestAWriteOfAKeyOfTheWrongKindIsRejected();
  TestAnUnknownKeyRefusesTheWholeWriteAndAppliesNothing();
  TestAWritePastTheValuesLimitIsRefusedWholeAndAppliesNothing();
  TestAnAppIdWith64ClientsRefusesAnotherAndOtherAppIdsDoNot();
  TestAConnectionsOpenConfigsAreCounted();
  TestANewNameIsRefusedWhen64AreStoredButAStoredOneOpens();
  TestOnly63NamesStoredStillOpensANewOne();
  return check_status();
}
