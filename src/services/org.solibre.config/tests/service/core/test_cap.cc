// Covers: config-service R4, R38, R40, R48
//
// The cap on failing configs: what makes a config fail, whose it counts for,
// and which opens it refuses.
#include <cstdint>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "core/types.h"
#include "fakes.h"
#include "service/core/configs.h"
#include "service/core/entry.h"
#include "service/core/ports.h"

// The counts, errnos and times are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::CapClass;
using solibre::config::ClientRef;
using solibre::config::OpenProblem;
using solibre::config::Value;
using Rig = solibre::config::testing::ConfigsRig;
using solibre::config::testing::Path;
using solibre::config::testing::SettingsAddress;
using solibre::config::testing::SettingsTree;
using solibre::config::testing::WiderSettingsTree;

constexpr int kNoEntry = 2;
constexpr int kIo = 5;
constexpr int kNoSpace = 28;

ClientRef Client(std::uint32_t i) { return ClientRef{.conn = i, .handle = 1}; }

solibre::config::Address Named(std::uint32_t i, const std::string &app) {
  return SettingsAddress("c" + std::to_string(i), app);
}

// Opens configs `from` to `to` of one app id each for a client of `cap` and
// writes a key of each, on a healthy disk.
void OpenAndWrite(Rig &rig, std::uint32_t from, std::uint32_t to,
                  CapClass cap) {
  for (std::uint32_t i = from; i <= to; ++i) {
    rig.Open(Client(i), SettingsTree(), Named(i, "org.app" + std::to_string(i)),
             0, cap);
    rig.Write(Client(i), {Path("a", Value::String("w"))}, 0);
  }
}

// Makes the writes fail at the first debounce.
void FailTheDisk(Rig &rig) {
  rig.files.write_error = kNoSpace;
  rig.Tick(1000);
}

bool OpensFor(Rig &rig, std::uint32_t i, CapClass cap) {
  const auto opened =
      rig.configs.Open(Client(i), cap, Named(i, "org.app" + std::to_string(i)),
                       SettingsTree(), 2000);
  if (!opened.has_value()) {
    CHECK(opened.error() == OpenProblem::kTooManyKept);
  }
  return opened.has_value();
}

void TestSixtyFourConfigsWrittenInOneDebounceRefuseNoOpen() {
  Rig rig;
  OpenAndWrite(rig, 1, 64, CapClass::kApp);
  CHECK(OpensFor(rig, 65, CapClass::kApp));
  CHECK(OpensFor(rig, 66, CapClass::kOther));
}

void TestAConfigFailsFromItsFirstFailedWrite() {
  Rig rig;
  OpenAndWrite(rig, 1, 64, CapClass::kExempt);
  FailTheDisk(rig);
  CHECK(!OpensFor(rig, 65, CapClass::kApp));
  CHECK(!OpensFor(rig, 66, CapClass::kOther));
  CHECK(OpensFor(rig, 67, CapClass::kExempt));
}

void TestSixtyThreeFailingConfigsRefuseNoOpen() {
  Rig rig;
  OpenAndWrite(rig, 1, 63, CapClass::kExempt);
  FailTheDisk(rig);
  CHECK(OpensFor(rig, 64, CapClass::kOther));
}

void TestAFailingConfigCountsThroughRetriesAndNewWritesUntilAWriteSucceeds() {
  Rig rig;
  OpenAndWrite(rig, 1, 64, CapClass::kExempt);
  FailTheDisk(rig);
  rig.Tick(3000);
  rig.Write(Client(1), {Path("n", Value::Int(2))}, 3100);
  CHECK(!OpensFor(rig, 65, CapClass::kOther));
  rig.files.write_error = 0;
  rig.Tick(10000);
  rig.Tick(20000);
  CHECK(OpensFor(rig, 65, CapClass::kOther));
}

void TestAConfigWhoseWalkFailsWithClientKeysUnwrittenCounts() {
  Rig rig;
  OpenAndWrite(rig, 1, 64, CapClass::kExempt);
  // The scope root goes: the files are gone and the walk fails.
  for (std::uint32_t i = 1; i <= 64; ++i) {
    rig.files.Delete(Named(i, "org.app" + std::to_string(i)));
  }
  rig.files.prepare_error = kNoEntry;
  rig.Tick(1000);
  CHECK(!OpensFor(rig, 65, CapClass::kOther));
}

void TestAConfigWhoseReadFailsWithClientKeysUnwrittenCounts() {
  Rig rig;
  OpenAndWrite(rig, 1, 64, CapClass::kExempt);
  rig.files.read_error = kIo;
  for (std::uint32_t i = 1; i <= 64; ++i) {
    rig.files.Edit(Named(i, "org.app" + std::to_string(i)),
                   "config schema=2 {\n a \"hand\"\n}\n");
    rig.configs.FileEvent(Named(i, "org.app" + std::to_string(i)), 100);
  }
  rig.Tick(300);
  CHECK(!OpensFor(rig, 65, CapClass::kOther));
}

void TestAConfigWithNoClientKeysUnwrittenNeverCounts() {
  Rig rig;
  rig.files.prepare_error = kNoEntry;
  for (std::uint32_t i = 1; i <= 70; ++i) {
    CHECK(OpensFor(rig, i, CapClass::kOther));
  }
}

void TestTheClassMovesWithTheWriteThatLeavesTheConfigUnwritten() {
  Rig rig;
  OpenAndWrite(rig, 1, 48, CapClass::kApp);
  FailTheDisk(rig);
  CHECK(!OpensFor(rig, 100, CapClass::kApp));
  // A root client writes one of them: it counts for root now.
  rig.Open(Client(200), SettingsTree(), Named(1, "org.app1"), 2000,
           CapClass::kExempt);
  rig.Write(Client(200), {Path("n", Value::Int(3))}, 2100);
  CHECK(OpensFor(rig, 101, CapClass::kApp));
  // The app's own write there makes the 48th again.
  rig.Write(Client(101), {Path("a", Value::String("w"))}, 2200);
  CHECK(!OpensFor(rig, 102, CapClass::kApp));
}

void TestTheLimitOf48CountsOnlyEntriesLastWrittenByApp() {
  Rig rig;
  OpenAndWrite(rig, 1, 20, CapClass::kApp);
  OpenAndWrite(rig, 21, 60, CapClass::kOther);
  FailTheDisk(rig);
  // 60 are failing and 20 of them are app's: app and others are still let in.
  CHECK(OpensFor(rig, 100, CapClass::kApp));
  CHECK(OpensFor(rig, 101, CapClass::kOther));
}

void TestAppIsRefusedAt48OfItsOwnWhileOthersAndRootStillOpen() {
  Rig rig;
  OpenAndWrite(rig, 1, 48, CapClass::kApp);
  FailTheDisk(rig);
  CHECK(!OpensFor(rig, 100, CapClass::kApp));
  CHECK(OpensFor(rig, 101, CapClass::kOther));
  CHECK(OpensFor(rig, 102, CapClass::kExempt));
}

void TestRootAndTheDisplayAreNeverRefusedAndOthersAreAt64() {
  Rig rig;
  OpenAndWrite(rig, 1, 64, CapClass::kOther);
  FailTheDisk(rig);
  CHECK(OpensFor(rig, 100, CapClass::kExempt));
  CHECK(!OpensFor(rig, 101, CapClass::kOther));
  CHECK(!OpensFor(rig, 102, CapClass::kApp));
}

void TestAConfigAlreadyHeldStillOpensWhileThereAreTooManyFailing() {
  Rig rig;
  OpenAndWrite(rig, 1, 64, CapClass::kExempt);
  FailTheDisk(rig);
  CHECK(rig.configs
            .Open(Client(300), CapClass::kApp, Named(1, "org.app1"),
                  SettingsTree(), 2000)
            .has_value());
}

void TestClosesPast64KeepEveryChange() {
  Rig rig;
  OpenAndWrite(rig, 1, 70, CapClass::kExempt);
  FailTheDisk(rig);
  for (std::uint32_t i = 1; i <= 70; ++i) {
    rig.Close(Client(i), 2000);
  }
  CHECK(rig.configs.EntryCount() == 70);
  rig.files.write_error = 0;
  rig.Tick(10000);
  rig.Tick(100000);
  CHECK(rig.configs.EntryCount() == 0);
  CHECK(rig.Text(Named(70, "org.app70")).find("a \"w\"") != std::string::npos);
}

void TestA64thKeptConfigReopensWithItsValueWhileTheCapRefusesNewOnes() {
  Rig rig;
  OpenAndWrite(rig, 1, 64, CapClass::kApp);
  FailTheDisk(rig);
  for (std::uint32_t i = 1; i <= 64; ++i) {
    rig.Close(Client(i), 2000);
  }
  CHECK(!OpensFor(rig, 65, CapClass::kOther));
  const auto again = rig.configs.Open(
      Client(500), CapClass::kApp, Named(7, "org.app7"), SettingsTree(), 2100);
  CHECK(again.has_value());
  CHECK(again->values[0] == Value::String("w"));
}

void TestAnotherSchemaIsInConflictWhileTheConfigIsFailing() {
  Rig rig;
  OpenAndWrite(rig, 1, 1, CapClass::kApp);
  FailTheDisk(rig);
  rig.Close(Client(1), 2000);
  const auto other =
      rig.configs.Open(Client(2), CapClass::kApp, Named(1, "org.app1"),
                       WiderSettingsTree(), 2100);
  CHECK(other.has_value());
  CHECK(rig.log.Count("schema conflict") == 1);
}

void TestAConfigWhoseWriteCameBackIsNoLongerFailing() {
  Rig rig;
  OpenAndWrite(rig, 1, 64, CapClass::kOther);
  FailTheDisk(rig);
  rig.files.write_error = 0;
  rig.Tick(3000);
  CHECK(OpensFor(rig, 65, CapClass::kOther));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestSixtyFourConfigsWrittenInOneDebounceRefuseNoOpen();
  TestAConfigFailsFromItsFirstFailedWrite();
  TestSixtyThreeFailingConfigsRefuseNoOpen();
  TestAFailingConfigCountsThroughRetriesAndNewWritesUntilAWriteSucceeds();
  TestAConfigWhoseWalkFailsWithClientKeysUnwrittenCounts();
  TestAConfigWhoseReadFailsWithClientKeysUnwrittenCounts();
  TestAConfigWithNoClientKeysUnwrittenNeverCounts();
  TestTheClassMovesWithTheWriteThatLeavesTheConfigUnwritten();
  TestTheLimitOf48CountsOnlyEntriesLastWrittenByApp();
  TestAppIsRefusedAt48OfItsOwnWhileOthersAndRootStillOpen();
  TestRootAndTheDisplayAreNeverRefusedAndOthersAreAt64();
  TestAConfigAlreadyHeldStillOpensWhileThereAreTooManyFailing();
  TestClosesPast64KeepEveryChange();
  TestA64thKeptConfigReopensWithItsValueWhileTheCapRefusesNewOnes();
  TestAnotherSchemaIsInConflictWhileTheConfigIsFailing();
  TestAConfigWhoseWriteCameBackIsNoLongerFailing();
  return check_status();
}
