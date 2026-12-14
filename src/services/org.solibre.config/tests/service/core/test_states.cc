// Covers: config-service R30, R31, R40, R41, R52, R53
//
// An entry's states and loads against fake files: the retries of a failed
// write, read and walk with their backoffs, each cause of a load, a hand edit
// read once it settles, and what is served while the file can't be read.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "core/types.h"
#include "core/values.h"
#include "fakes.h"
#include "service/core/configs.h"
#include "service/core/entry.h"
#include "service/core/ports.h"

// The times, errnos and counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::ClientRef;
using solibre::config::Notice;
using solibre::config::Value;
using solibre::config::testing::Path;
using solibre::config::testing::SettingsAddress;
using solibre::config::testing::SettingsTree;
using Rig = solibre::config::testing::ConfigsRig;

constexpr ClientRef kA{.conn = 1, .handle = 1};
constexpr ClientRef kB{.conn = 2, .handle = 1};
constexpr int kNoEntry = 2;
constexpr int kIo = 5;
constexpr int kNoSpace = 28;

const char *const kFile = "/s/org.example/2/settings.kdl";
// A file that holds every key of the settings schema, `a` as given.
const char *const kStored =
    "config schema=2 {\n a \"stored\"\n n 1\n g {\n  b #true\n }\n}\n";

bool Has(const std::string &text, const std::string &part) {
  return text.find(part) != std::string::npos;
}

int Writes(const Rig &rig) { return rig.files.writes; }

int Calls(const Rig &rig, const std::string &call) {
  int count = 0;
  for (const std::string &made : rig.files.calls) {
    count += made == call ? 1 : 0;
  }
  return count;
}

// The waits between a failing write's tries, given by NextDue.
std::vector<double> RetryWaits(Rig &rig, int tries) {
  std::vector<double> waits;
  for (int i = 0; i < tries; ++i) {
    const auto due = rig.configs.NextDue();
    CHECK(due.has_value());
    if (!due.has_value()) {
      break;
    }
    const double before = *due;
    rig.Tick(before);
    const auto after = rig.configs.NextDue();
    CHECK(after.value_or(0) > before);
    waits.push_back(after.value_or(0) - before);
  }
  return waits;
}

void TestAFailedWriteIsTriedAgainAfterOneSecondDoublingToSixtySeconds() {
  Rig rig;
  rig.Open(kA);
  rig.files.write_error = kNoSpace;
  rig.Write(kA, {Path("a", Value::String("w"))}, 0);
  CHECK(rig.configs.NextDue() == 1000.0);
  CHECK(RetryWaits(rig, 9) ==
        (std::vector<double>{1000, 2000, 4000, 8000, 16000, 32000, 60000, 60000,
                             60000}));
  CHECK(rig.log.lines[0] == std::string("config-service: cannot write ") +
                                kFile +
                                ": No space left on device; retrying in 1 s");
}

void TestAWriteThatSucceedsEndsTheRetriesAndResetsTheWait() {
  Rig rig;
  rig.Open(kA);
  rig.files.write_error = kNoSpace;
  rig.Write(kA, {Path("a", Value::String("w"))}, 0);
  rig.Tick(1000);
  rig.Tick(3000);
  rig.files.write_error = 0;
  rig.Tick(7000);
  CHECK(!rig.configs.NextDue().has_value());
  CHECK(Has(rig.Text(), "a \"w\""));
  // The next failure starts from one second again.
  rig.files.write_error = kNoSpace;
  rig.Write(kA, {Path("a", Value::String("v"))}, 8000);
  rig.Tick(9000);
  CHECK(rig.configs.NextDue() == 10000.0);
}

void TestTheValuesAreServedWhileAWriteFails() {
  Rig rig;
  rig.Open(kA);
  rig.Open(kB);
  rig.files.write_error = kNoSpace;
  rig.Write(kA, {Path("a", Value::String("kept"))}, 0);
  rig.Tick(1000);
  CHECK(rig.Open(ClientRef{.conn = 3, .handle = 1})[0] ==
        Value::String("kept"));
}

void TestAnOpenReadsTheFileWhateverItsStampAndTellsTheEarlierHolders() {
  Rig rig;
  rig.Open(kA);
  rig.files.Edit(SettingsAddress(), "config schema=2 {\n a \"hand\"\n}\n");
  const auto opened = rig.configs.Open(kB, solibre::config::CapClass::kApp,
                                       SettingsAddress(), SettingsTree(), 10);
  CHECK(opened.has_value());
  CHECK(opened->values[0] == Value::String("hand"));
  CHECK(opened->notices.size() == 1);
  CHECK(opened->notices[0].to == kA);
  CHECK(opened->notices[0].changed == std::vector<solibre::config::PathValue>{
                                          Path("a", Value::String("hand"))});
}

void TestAFileEventReadsTheFileOnceItHasSettledAndGivesOneEventPerClient() {
  Rig rig;
  rig.Open(kA);
  rig.Open(kB);
  rig.files.Edit(
      SettingsAddress(),
      "config schema=2 {\n a \"hand\"\n n 3\n g {\n  b #true\n }\n}\n");
  rig.configs.FileEvent(SettingsAddress(), 5000);
  rig.configs.FileEvent(SettingsAddress(), 5050);
  rig.configs.FileEvent(SettingsAddress(), 5100);
  // The read waits until the events have stopped for 200 ms.
  CHECK(rig.configs.NextDue() == 5300.0);
  CHECK(rig.Tick(5299).empty());
  const std::vector<Notice> notices = rig.Tick(5300);
  CHECK(notices.size() == 2);
  CHECK(notices[0].changed.size() == 2);
  CHECK(!rig.configs.NextDue().has_value());
}

void TestAHandEditStillBeingWrittenIsReadOnceItIsQuietButNotLaterThan800Ms() {
  Rig rig;
  rig.Open(kA);
  rig.configs.FileEvent(SettingsAddress(), 5000);
  rig.configs.FileEvent(SettingsAddress(), 5150);
  rig.configs.FileEvent(SettingsAddress(), 5300);
  CHECK(rig.configs.NextDue() == 5500.0);
  // Events that never stop don't hold the read back for ever.
  for (int at = 5450; at <= 5750; at += 150) {
    rig.configs.FileEvent(SettingsAddress(), at);
  }
  CHECK(rig.configs.NextDue() == 5800.0);
}

void TestAServicesOwnWriteGivesNoReloadAndNoEvent() {
  Rig rig;
  rig.Open(kA);
  rig.Write(kA, {Path("a", Value::String("mine"))}, 0);
  rig.Tick(1000);
  const int reads = Calls(rig, "read");
  const int walks = Calls(rig, "prepare");
  rig.configs.FileEvent(SettingsAddress(), 1100);
  CHECK(rig.Tick(1300).empty());
  CHECK(Calls(rig, "read") == reads);
  CHECK(Calls(rig, "prepare") == walks);
}

void TestAFileDeletedByHandIsBuiltAgainAtOnce() {
  Rig rig;
  rig.Open(kA);
  rig.files.Delete(SettingsAddress());
  rig.configs.FileEvent(SettingsAddress(), 100);
  rig.Tick(300);
  CHECK(Has(rig.Text(), "config schema=2"));
}

void TestAHandEditIsLoadedAndKeptBeforeAWriteOverIt() {
  Rig rig;
  rig.Open(kA);
  rig.files.Edit(SettingsAddress(),
                 "config schema=2 {\n a \"hand\"\n unknown 1\n}\n");
  rig.Write(kA, {Path("n", Value::Int(5))}, 0);
  const std::vector<Notice> notices = rig.Tick(1000);
  CHECK(notices.size() == 1);
  CHECK(Has(rig.Text(), "a \"hand\""));
  CHECK(Has(rig.Text(), "n 5"));
  CHECK(Has(rig.Text(), "unknown 1"));
}

void TestAWriteThatLoadedAfreshWatchesTheConfigAgain() {
  Rig rig;
  rig.Open(kA);
  rig.files.Delete(SettingsAddress());
  rig.watches.watched.clear();
  rig.Write(kA, {Path("a", Value::String("w"))}, 0);
  rig.Tick(1000);
  CHECK(rig.watches.watched.contains(SettingsAddress()));
}

void TestAFileThatCantBeReadServesTheDefaultsAndIsReadAgain() {
  Rig rig;
  rig.files.Edit(SettingsAddress(), kStored);
  rig.files.read_error = kIo;
  CHECK(rig.Open(kA)[0] == Value::String("x"));
  CHECK(rig.log.lines.size() == 1);
  CHECK(rig.log.lines[0] == std::string("config-service: cannot read ") +
                                kFile +
                                ": Input/output error; retrying in 1 s");
  CHECK(rig.configs.NextDue() == 1000.0);
  rig.Tick(1000);
  CHECK(rig.log.Count("retrying in 2 s") == 1);
  rig.files.read_error = 0;
  const std::vector<Notice> notices = rig.Tick(3000);
  CHECK(notices.size() == 1);
  CHECK(notices[0].changed[0] == Path("a", Value::String("stored")));
  CHECK(!rig.configs.NextDue().has_value());
}

void TestNothingIsWrittenOverAFileThatCouldNotBeRead() {
  Rig rig;
  rig.files.Edit(SettingsAddress(), kStored);
  rig.files.read_error = kIo;
  rig.Open(kA);
  rig.Write(kA, {Path("n", Value::Int(4))}, 0);
  const int writes = Writes(rig);
  rig.Tick(1000);
  rig.Tick(3000);
  CHECK(Writes(rig) == writes);
  // The write the client made is merged once the file reads.
  rig.files.read_error = 0;
  rig.Tick(7000);
  rig.Tick(8000);
  CHECK(Has(rig.Text(), "a \"stored\""));
  CHECK(Has(rig.Text(), "n 4"));
}

void TestAnOpenOfAHeldConfigWhoseReadFailsKeepsEveryClientOnTheValuesHeld() {
  Rig rig;
  rig.Open(kA);
  rig.Write(kA, {Path("a", Value::String("held"))}, 0);
  rig.files.read_error = kIo;
  rig.files.Edit(SettingsAddress(), "config schema=2 {\n a \"other\"\n}\n");
  const auto opened = rig.configs.Open(kB, solibre::config::CapClass::kApp,
                                       SettingsAddress(), SettingsTree(), 10);
  CHECK(opened.has_value());
  CHECK(opened->values[0] == Value::String("held"));
  CHECK(opened->notices.empty());
  CHECK(rig.log.Count("cannot read") == 1);
}

void TestAnOpenOfAReadFailingConfigReadsWhateverTheStamp() {
  Rig rig;
  rig.Open(kA);
  rig.files.read_error = kIo;
  rig.files.Edit(SettingsAddress(), "config schema=2 {\n a \"back\"\n}\n");
  rig.Open(kB, SettingsTree(), SettingsAddress(), 10);
  rig.files.read_error = 0;
  const auto opened = rig.configs.Open(ClientRef{.conn = 3, .handle = 1},
                                       solibre::config::CapClass::kApp,
                                       SettingsAddress(), SettingsTree(), 20);
  CHECK(opened.has_value());
  CHECK(opened->values[0] == Value::String("back"));
  CHECK(opened->notices.size() == 2);
}

void TestAScopeRootGoneOnAReloadIsAFailedReadAndKeepsTheValues() {
  Rig rig;
  rig.Open(kA);
  rig.files.Edit(SettingsAddress(), "config schema=2 {\n a \"hand\"\n}\n");
  rig.files.prepare_error = kNoEntry;
  rig.configs.FileEvent(SettingsAddress(), 0);
  CHECK(rig.Tick(200).empty());
  CHECK(rig.log.lines.size() == 1);
  CHECK(rig.log.lines[0] == std::string("config-service: cannot read ") +
                                kFile +
                                ": No such file or directory; retrying in 1 s");
  CHECK(rig.configs.NextDue() == 1200.0);
}

void TestARootThatComesBackIsReadWithNoWriteAndNoCannotWriteLine() {
  Rig rig;
  rig.Open(kA);
  const int writes = Writes(rig);
  rig.files.Edit(SettingsAddress(), kStored);
  rig.files.prepare_error = kNoEntry;
  rig.configs.FileEvent(SettingsAddress(), 0);
  rig.Tick(200);
  rig.files.prepare_error = 0;
  const std::vector<Notice> notices = rig.Tick(1200);
  CHECK(notices.size() == 1);
  CHECK(Writes(rig) == writes);
  CHECK(rig.log.Count("cannot write") == 0);
  CHECK(!rig.configs.NextDue().has_value());
}

void TestAnUnreachableEntryWithUnwrittenChangesLoadsThenWrites() {
  Rig rig;
  rig.Open(kA);
  rig.Write(kA, {Path("n", Value::Int(6))}, 0);
  rig.files.Delete(SettingsAddress());
  rig.files.prepare_error = kNoEntry;
  rig.Tick(1000);
  CHECK(rig.log.Count("cannot write") == 1);
  CHECK(rig.log.Count("retrying in 1 s") == 1);
  const int writes = Writes(rig);
  rig.Tick(2000);
  CHECK(Writes(rig) == writes);
  rig.files.prepare_error = 0;
  rig.Tick(4000);
  CHECK(Writes(rig) == writes + 1);
  CHECK(Has(rig.Text(), "n 6"));
  CHECK(!rig.configs.NextDue().has_value());
}

void TestOpensAndClosesDuringAnOutageLeaveNothingKept() {
  Rig rig;
  rig.files.prepare_error = kNoEntry;
  for (std::uint32_t i = 1; i <= 64; ++i) {
    const ClientRef client{.conn = i, .handle = 1};
    rig.Open(client, SettingsTree(), SettingsAddress("c" + std::to_string(i)),
             0);
    rig.Close(client, 1);
  }
  CHECK(rig.configs.EntryCount() == 0);
  CHECK(Writes(rig) == 0);
}

void TestFlushAllTriesAFailingWriteOnceMore() {
  Rig rig;
  rig.Open(kA);
  rig.files.write_error = kNoSpace;
  rig.Write(kA, {Path("a", Value::String("w"))}, 0);
  const std::size_t batches = rig.files.batches.size();
  rig.configs.FlushAll(10);
  // The failed config is in the first batch and again in a second one.
  CHECK(rig.files.batches.size() == batches + 2);
  CHECK(rig.files.batches.back() == std::vector{SettingsAddress()});
  rig.files.write_error = 0;
  rig.configs.FlushAll(20);
  CHECK(Has(rig.Text(), "a \"w\""));
}

void TestFlushAllHandsEveryUnwrittenConfigToOneBatch() {
  Rig rig;
  const auto one = SettingsAddress("settings");
  const auto two = SettingsAddress("other");
  const auto three = SettingsAddress("third", "org.other");
  const ClientRef c1{.conn = 1, .handle = 1};
  const ClientRef c2{.conn = 1, .handle = 2};
  const ClientRef c3{.conn = 1, .handle = 3};
  rig.Open(c1, SettingsTree(), one);
  rig.Open(c2, SettingsTree(), two);
  rig.Open(c3, SettingsTree(), three);
  rig.Open(kB, SettingsTree(), SettingsAddress("quiet"));
  for (const ClientRef &client : {c1, c2, c3}) {
    rig.Write(client, {Path("a", Value::String("1"))}, 0);
  }
  const int single = Calls(rig, "write");
  rig.configs.FlushAll(10);
  // One call for all three, none for the config with nothing unwritten, and
  // no write of the one-file kind.
  CHECK(Calls(rig, "flush") == 1);
  CHECK(Calls(rig, "write") == single);
  CHECK(rig.files.batches.size() == 1);
  CHECK(rig.files.batches.front().size() == 3);
  CHECK(Has(rig.Text(one), "a \"1\""));
  rig.configs.FlushAll(20);
  CHECK(Calls(rig, "flush") == 1);
}

void TestFlushAllHandsFilesFlushNoMoreThanAChunkAtATime() {
  Rig rig;
  const std::size_t total = solibre::config::Configs::kFlushChunk * 2 + 22;
  for (std::size_t i = 0; i < total; ++i) {
    const ClientRef client{.conn = static_cast<std::uint32_t>(i + 1),
                           .handle = 1};
    rig.Open(client, SettingsTree(),
             SettingsAddress("c", "org.app" + std::to_string(i)));
    rig.Write(client, {Path("a", Value::String("w"))}, 0);
  }
  rig.configs.FlushAll(10);
  std::size_t flushed = 0;
  for (const auto &batch : rig.files.batches) {
    CHECK(batch.size() <= solibre::config::Configs::kFlushChunk);
    flushed += batch.size();
  }
  CHECK(flushed == total);
  CHECK(rig.files.batches.size() == 3);
}

void TestFlushAllTriesOnlyTheFailedConfigsAgain() {
  Rig rig;
  const auto good = SettingsAddress("settings");
  const auto bad = SettingsAddress("bad");
  const ClientRef other{.conn = 1, .handle = 2};
  rig.Open(kA, SettingsTree(), good);
  rig.Open(other, SettingsTree(), bad);
  rig.Write(kA, {Path("a", Value::String("w"))}, 0);
  rig.Write(other, {Path("a", Value::String("w"))}, 0);
  rig.files.write_error = kNoSpace;
  rig.files.failing_only = {bad};
  rig.configs.FlushAll(10);
  CHECK(rig.files.batches.size() == 2);
  CHECK(rig.files.batches[0].size() == 2);
  CHECK(rig.files.batches[1] == std::vector{bad});
  CHECK(Has(rig.Text(good), "a \"w\""));
}

void TestFlushAllWritesChangesStillInTheirDebounce() {
  Rig rig;
  rig.Open(kA);
  rig.Write(kA, {Path("a", Value::String("w"))}, 0);
  rig.configs.FlushAll(10);
  CHECK(Has(rig.Text(), "a \"w\""));
}

// A client opens, writes a key the full disk refuses, and closes.
void CloseWithAFailingWrite(Rig &rig) {
  rig.Open(kA);
  rig.files.write_error = kNoSpace;
  rig.Write(kA, {Path("a", Value::String("kept"))}, 0);
  rig.Close(kA, 10);
}

void TestAConfigClosedWithAFailingWriteIsKeptAndWrittenWhenTheDiskReturns() {
  Rig rig;
  CloseWithAFailingWrite(rig);
  CHECK(rig.configs.EntryCount() == 1);
  CHECK(!rig.watches.watched.contains(SettingsAddress()));
  rig.files.write_error = 0;
  rig.Tick(1010);
  rig.Tick(3010);
  CHECK(Has(rig.Text(), "a \"kept\""));
  CHECK(rig.configs.EntryCount() == 0);
}

void TestAKeptConfigReopenedIsWatchedAgain() {
  Rig rig;
  CloseWithAFailingWrite(rig);
  CHECK(!rig.watches.watched.contains(SettingsAddress()));
  rig.Open(kA, SettingsTree(), SettingsAddress(), 20);
  CHECK(rig.watches.watched.contains(SettingsAddress()));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAFailedWriteIsTriedAgainAfterOneSecondDoublingToSixtySeconds();
  TestAWriteThatSucceedsEndsTheRetriesAndResetsTheWait();
  TestTheValuesAreServedWhileAWriteFails();
  TestAnOpenReadsTheFileWhateverItsStampAndTellsTheEarlierHolders();
  TestAFileEventReadsTheFileOnceItHasSettledAndGivesOneEventPerClient();
  TestAHandEditStillBeingWrittenIsReadOnceItIsQuietButNotLaterThan800Ms();
  TestAServicesOwnWriteGivesNoReloadAndNoEvent();
  TestAFileDeletedByHandIsBuiltAgainAtOnce();
  TestAHandEditIsLoadedAndKeptBeforeAWriteOverIt();
  TestAWriteThatLoadedAfreshWatchesTheConfigAgain();
  TestAFileThatCantBeReadServesTheDefaultsAndIsReadAgain();
  TestNothingIsWrittenOverAFileThatCouldNotBeRead();
  TestAnOpenOfAHeldConfigWhoseReadFailsKeepsEveryClientOnTheValuesHeld();
  TestAnOpenOfAReadFailingConfigReadsWhateverTheStamp();
  TestAScopeRootGoneOnAReloadIsAFailedReadAndKeepsTheValues();
  TestARootThatComesBackIsReadWithNoWriteAndNoCannotWriteLine();
  TestAnUnreachableEntryWithUnwrittenChangesLoadsThenWrites();
  TestOpensAndClosesDuringAnOutageLeaveNothingKept();
  TestFlushAllTriesAFailingWriteOnceMore();
  TestFlushAllHandsEveryUnwrittenConfigToOneBatch();
  TestFlushAllHandsFilesFlushNoMoreThanAChunkAtATime();
  TestFlushAllTriesOnlyTheFailedConfigsAgain();
  TestFlushAllWritesChangesStillInTheirDebounce();
  TestAConfigClosedWithAFailingWriteIsKeptAndWrittenWhenTheDiskReturns();
  TestAKeptConfigReopenedIsWatchedAgain();
  return check_status();
}
