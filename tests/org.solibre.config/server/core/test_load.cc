// Covers: config-server R24, R27, R28, R32, R33, R34, R35, R40, R41
//
// How a document is got: each outcome of the repair walk, a file read or left
// unread by its stamp, a broken one moved aside, and what a missing file
// becomes.
#include "server/core/load.h"

#include <kdl.h>

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "../../../support/check.h"
#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"
#include "fakes.h"
#include "file/fixup.h"
#include "server/core/document.h"
#include "server/core/layout.h"
#include "server/core/ports.h"

// The errnos are Linux's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::Address;
using solibre::config::ConfigNode;
using solibre::config::Conversion;
using solibre::config::ConvertOp;
using solibre::config::Defaults;
using solibre::config::Effective;
using solibre::config::Layout;
using solibre::config::Loader;
using solibre::config::LoadOutcome;
using solibre::config::MigrationStep;
using solibre::config::MoveOp;
using solibre::config::SchemaTree;
using solibre::config::ScopeRoots;
using solibre::config::Source;
using solibre::config::Stamp;
using solibre::config::Value;
using solibre::config::testing::FakeFiles;
using solibre::config::testing::FakeLog;
using KindOf = solibre::config::LoadOutcome::Kind;

constexpr int kIo = 5;
constexpr int kNotADirectory = 20;

// NestedTree with the step from 1 that renames `old` to `foo`.
SchemaTree Tree() {
  SchemaTree tree = solibre::config::testing::NestedTree();
  tree.steps.push_back(
      MigrationStep{.from = 1, .ops = {MoveOp{.from = "old", .to = "foo"}}});
  return tree;
}

Address Where() { return solibre::config::testing::SettingsAddress(); }

const char *const kFile =
    "config-server: "
    "/s/org.example/2/settings.kdl";

// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Rig {
  FakeFiles files;
  FakeLog log;
  Layout layout{ScopeRoots{.edition = "/s", .machine = "/m"}};
  Loader loader{files, layout, log};
  SchemaTree tree = Tree();

  LoadOutcome Load(const std::optional<Stamp> &last = std::nullopt) {
    return loader.Load(Where(), tree, last);
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

std::string FileOf(const std::string &body) {
  return "config schema=2 {\n" + body + "}\n";
}

bool IsDefaults(const solibre::kdl::Document &document,
                const SchemaTree &tree) {
  const auto found = Effective(ConfigNode(document), tree);
  return found.missing.empty() && found.invalid.empty() &&
         found.values == Defaults(tree);
}

bool Called(const Rig &rig, const std::string &call) {
  return std::ranges::find(rig.files.calls, call) != rig.files.calls.end();
}

void TestAFileWhoseStampIsNewIsReadAndChecked() {
  Rig rig;
  rig.files.Edit(Where(), FileOf(" foo \"hand\"\n"));
  const LoadOutcome outcome = rig.Load();
  CHECK(outcome.kind == KindOf::kRead);
  CHECK(outcome.stamp == rig.files.StampOf(Where()));
  CHECK(Effective(ConfigNode(outcome.document), rig.tree).values[0] ==
        Value::String("hand"));
  CHECK(rig.log.lines.empty());
}

void TestAFileWhoseStampIsTheLastIsNotRead() {
  Rig rig;
  rig.files.Edit(Where(), FileOf(" foo \"hand\"\n"));
  const std::optional<Stamp> stamp = rig.files.StampOf(Where());
  rig.files.calls.clear();
  const LoadOutcome outcome = rig.Load(stamp);
  CHECK(outcome.kind == KindOf::kUnchanged);
  CHECK(!Called(rig, "read"));
}

void TestAFileWhoseStampDiffersFromTheLastIsRead() {
  Rig rig;
  rig.files.Edit(Where(), FileOf(" foo \"one\"\n"));
  const std::optional<Stamp> old = rig.files.StampOf(Where());
  rig.files.Edit(Where(), FileOf(" foo \"two\"\n"));
  const LoadOutcome outcome = rig.Load(old);
  CHECK(outcome.kind == KindOf::kRead);
  CHECK(Effective(ConfigNode(outcome.document), rig.tree).values[0] ==
        Value::String("two"));
}

void TestWithNoLastStampTheFileIsReadWhateverItsStamp() {
  Rig rig;
  rig.files.Edit(Where(), FileOf(" foo \"x\"\n"));
  rig.files.calls.clear();
  CHECK(rig.Load().kind == KindOf::kRead);
  CHECK(Called(rig, "read"));
}

void TestAFailedWalkIsUnreachableWithItsErrno() {
  Rig rig;
  rig.files.prepare_error = kNotADirectory;
  const LoadOutcome outcome = rig.Load();
  CHECK(outcome.kind == KindOf::kUnreachable);
  CHECK(outcome.error == kNotADirectory);
  CHECK(!Called(rig, "read"));
  CHECK(rig.log.lines.empty());
}

void TestAFileThatCantBeReadIsReadFailedAndNothingIsMovedAside() {
  Rig rig;
  rig.files.Edit(Where(), FileOf(""));
  rig.files.read_error = kIo;
  const LoadOutcome outcome = rig.Load();
  CHECK(outcome.kind == KindOf::kReadFailed);
  CHECK(outcome.error == kIo);
  CHECK(!Called(rig, "move-aside"));
}

void TestABrokenFileIsMovedAsideAndTheDefaultsBuilt() {
  Rig rig;
  rig.files.Edit(Where(), "config schema=2 {");
  const LoadOutcome outcome = rig.Load();
  CHECK(outcome.kind == KindOf::kBuilt);
  CHECK(IsDefaults(outcome.document, rig.tree));
  CHECK(Called(rig, "move-aside"));
  CHECK(rig.log.lines.size() == 1);
  CHECK(rig.log.lines[0].starts_with(std::string(kFile) + ": broken ("));
  CHECK(rig.log.lines[0].ends_with(
      "); moved to settings.kdl.broken-20261115T101010Z"));
}

void TestEachR27ProblemMovesTheFileAside() {
  for (const std::string &text :
       {std::string("config schema=2 { foo \"\xff\" }"),
        std::string("other 1\n"), std::string("config schema=7 {\n}\n"),
        std::string(256 * 1024 + 1, ' ')}) {
    Rig rig;
    rig.files.Edit(Where(), text);
    CHECK(rig.Load().kind == KindOf::kBuilt);
    CHECK(rig.log.lines.size() == 1);
  }
}

void TestAFailedMoveAsideIsReadFailedSoNothingIsWrittenOverTheFile() {
  Rig rig;
  rig.files.Edit(Where(), "not kdl {");
  rig.files.move_aside_error = kIo;
  const LoadOutcome outcome = rig.Load();
  CHECK(outcome.kind == KindOf::kReadFailed);
  CHECK(outcome.error == kIo);
  CHECK(rig.log.lines.empty());
}

void TestAFileThatPrepareMovedAsideIsBuiltFromTheDefaultsNotMigrated() {
  Rig rig;
  rig.files.prepare_outcome = FakeFiles::Outcome::kMovedAside;
  rig.files.source = Source{
      .version = 1, .text = std::string("config schema=1 {\n old \"x\"\n}\n")};
  const LoadOutcome outcome = rig.Load();
  CHECK(outcome.kind == KindOf::kBuilt);
  CHECK(IsDefaults(outcome.document, rig.tree));
  CHECK(!Called(rig, "find-source"));
  CHECK(rig.log.lines.empty());
}

void TestAMissingFileWithNoOlderVersionIsBuiltFromTheDefaults() {
  Rig rig;
  const LoadOutcome outcome = rig.Load();
  CHECK(outcome.kind == KindOf::kBuilt);
  CHECK(IsDefaults(outcome.document, rig.tree));
  CHECK(Called(rig, "find-source"));
  CHECK(rig.log.lines.empty());
}

void TestAMissingFileIsMigratedFromTheOlderVersionFound() {
  Rig rig;
  // Versions 1 and 3 are stored and 2 is asked for: the edge finds 1.
  rig.files.source =
      Source{.version = 1,
             .text = std::string("config schema=1 {\n old \"moved\"\n}\n")};
  const LoadOutcome outcome = rig.Load();
  CHECK(outcome.kind == KindOf::kBuilt);
  const auto found = Effective(ConfigNode(outcome.document), rig.tree);
  CHECK(found.values[0] == Value::String("moved"));
  CHECK(found.missing.empty());
  CHECK(rig.log.lines == std::vector<std::string>{std::string(kFile) +
                                                  ": migrated from version 1"});
}

void TestAMigratedInvalidValueIsReplacedByItsDefault() {
  Rig rig;
  rig.files.source = Source{
      .version = 1, .text = std::string("config schema=1 {\n old 5\n}\n")};
  const LoadOutcome outcome = rig.Load();
  const auto found = Effective(ConfigNode(outcome.document), rig.tree);
  CHECK(found.invalid.empty());
  CHECK(found.values[0] == Value::String("bar"));
}

void TestAFailedOperationIsLoggedAndTheOthersStillRun() {
  Rig rig;
  rig.tree.steps.front().ops.emplace_back(
      ConvertOp{.path = "g/a", .conversion = Conversion::kStringToInt});
  rig.files.source = Source{
      .version = 1,
      .text = std::string(
          "config schema=1 {\n old \"kept\"\n g {\n  a \"zzz\"\n }\n}\n")};
  const LoadOutcome outcome = rig.Load();
  const auto found = Effective(ConfigNode(outcome.document), rig.tree);
  CHECK(found.values[0] == Value::String("kept"));
  CHECK(found.values[1] == Value::Int(1));
  CHECK(rig.log.Count(": migrated from version 1") == 1);
  CHECK(rig.log.Count(": migration from version 1: Convert failed at g/a") ==
        1);
}

void TestASourceThatCantBeReadGivesTheDefaultsWithItsLine() {
  Rig rig;
  rig.files.source = Source{
      .version = 1,
      .text = std::unexpected(solibre::config::FileFailure{.error = kIo})};
  const LoadOutcome outcome = rig.Load();
  CHECK(outcome.kind == KindOf::kBuilt);
  CHECK(IsDefaults(outcome.document, rig.tree));
  CHECK(rig.log.lines ==
        std::vector<std::string>{
            std::string(kFile) +
            ": cannot migrate from version 1 (Input/output error); using "
            "the defaults"});
}

void TestASourceThatIsBrokenGivesTheDefaultsAndIsLeftWhereItIs() {
  Rig rig;
  rig.files.source =
      Source{.version = 1, .text = std::string("config schema=1 {")};
  const LoadOutcome outcome = rig.Load();
  CHECK(outcome.kind == KindOf::kBuilt);
  CHECK(IsDefaults(outcome.document, rig.tree));
  CHECK(!Called(rig, "move-aside"));
  CHECK(rig.log.Count(": cannot migrate from version 1 (") == 1);
}

void TestASourceThatIsNotUtf8GivesTheDefaults() {
  Rig rig;
  rig.files.source = Source{
      .version = 1, .text = std::string("config schema=1 { old \"\xff\" }")};
  CHECK(IsDefaults(rig.Load().document, rig.tree));
  CHECK(rig.log.Count("(not UTF-8)") == 1);
}

void TestASourceWithNoStepFromItsVersionGivesTheDefaults() {
  Rig rig;
  rig.files.source = Source{
      .version = 5, .text = std::string("config schema=5 {\n old \"x\"\n}\n")};
  const LoadOutcome outcome = rig.Load();
  CHECK(outcome.kind == KindOf::kBuilt);
  CHECK(IsDefaults(outcome.document, rig.tree));
  CHECK(rig.log.lines ==
        std::vector<std::string>{std::string(kFile) +
                                 ": no migration from version 5; using the "
                                 "defaults"});
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAFileWhoseStampIsNewIsReadAndChecked();
  TestAFileWhoseStampIsTheLastIsNotRead();
  TestAFileWhoseStampDiffersFromTheLastIsRead();
  TestWithNoLastStampTheFileIsReadWhateverItsStamp();
  TestAFailedWalkIsUnreachableWithItsErrno();
  TestAFileThatCantBeReadIsReadFailedAndNothingIsMovedAside();
  TestABrokenFileIsMovedAsideAndTheDefaultsBuilt();
  TestEachR27ProblemMovesTheFileAside();
  TestAFailedMoveAsideIsReadFailedSoNothingIsWrittenOverTheFile();
  TestAFileThatPrepareMovedAsideIsBuiltFromTheDefaultsNotMigrated();
  TestAMissingFileWithNoOlderVersionIsBuiltFromTheDefaults();
  TestAMissingFileIsMigratedFromTheOlderVersionFound();
  TestAMigratedInvalidValueIsReplacedByItsDefault();
  TestAFailedOperationIsLoggedAndTheOthersStillRun();
  TestASourceThatCantBeReadGivesTheDefaultsWithItsLine();
  TestASourceThatIsBrokenGivesTheDefaultsAndIsLeftWhereItIs();
  TestASourceThatIsNotUtf8GivesTheDefaults();
  TestASourceWithNoStepFromItsVersionGivesTheDefaults();
  return check_status();
}
