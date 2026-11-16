// Covers: config-server R20, R22, R24, R27, R31, R33, R48
//
// The `Files` port over scratch trees run as root: preparing a config's path,
// reading, moving aside, finding a migration's source, writing atomically and
// listing the names stored.
#include "server/sys/config_files.h"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/scratch_tree.h"
#include "../core/fakes.h"
#include "files.h"
#include "server/core/document.h"
#include "server/core/layout.h"
#include "server/core/ports.h"
#include "server/core/repair.h"
#include "server/sys/copy.h"
#include "server/sys/tree.h"

// The modes, ids and sizes below are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace fs = std::filesystem;

using solibre::config::Address;
using solibre::config::ConfigFiles;
using solibre::config::FileFailure;
using solibre::config::FileText;
using solibre::config::kFileLimit;
using solibre::config::kRemoveDepth;
using solibre::config::Layout;
using solibre::config::Missing;
using solibre::config::MovedAside;
using solibre::config::Owner;
using solibre::config::ScopeRoots;
using solibre::config::Source;
using solibre::config::Stamp;
using solibre::config::Tree;
using solibre::config::testing::Chmod;
using solibre::config::testing::Chown;
using solibre::config::testing::CountEntries;
using solibre::config::testing::Exists;
using solibre::config::testing::FailedWith;
using solibre::config::testing::FakeLog;
using solibre::config::testing::Holds;
using solibre::config::testing::Mode;
using solibre::config::testing::Put;
using solibre::config::testing::Slurp;
using solibre::config::testing::StampIn;
using solibre::config::testing::Stat;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

constexpr uid_t kForeign = 4242;

std::string TextOf(const std::expected<FileText, FileFailure> &read) {
  return read.has_value() ? read->text : std::string("?");
}

std::optional<Stamp> StampOfRead(
    const std::expected<FileText, FileFailure> &read) {
  return read.has_value() ? std::optional<Stamp>(read->stamp) : std::nullopt;
}

std::optional<Stamp> StampOfWrite(
    const std::expected<Stamp, FileFailure> &stamp) {
  return stamp.has_value() ? std::optional<Stamp>(*stamp) : std::nullopt;
}

int VersionOf(const std::optional<Source> &source) {
  return source.has_value() ? source->version : -1;
}

std::string SourceText(const std::optional<Source> &source) {
  return source.has_value() && source->text.has_value() ? *source->text
                                                        : std::string("?");
}

Address Config(int version = 2, const std::string &name = "settings") {
  Address address;
  address.app = "org.example";
  address.version = version;
  address.name = name;
  return address;
}

// The files over a tree's `edition` folder, as the test's own user.
struct Rig {
  explicit Rig(const ScratchTree &tree)
      : root(fs::path(tree.Root()) / "edition"),
        layout(ScopeRoots{root.string(), (root / "../machine").string()}),
        walk(
            layout, Owner{::geteuid(), ::getegid()},
            [](std::string_view) { return false; }, log),
        files(layout, walk) {
    fs::create_directories(root);
  }

  [[nodiscard]] fs::path Folder(int version = 2) const {
    return root / "org.example" / std::to_string(version);
  }
  [[nodiscard]] fs::path File(int version = 2,
                              const std::string &name = "settings") const {
    return Folder(version) / (name + ".kdl");
  }
  [[nodiscard]] fs::path Staging() const {
    return Folder() / "settings.kdl.new";
  }

  // The members are the tests' to read.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  fs::path root;
  FakeLog log;
  Layout layout;
  Tree walk;
  ConfigFiles files;
  // NOLINTEND(misc-non-private-member-variables-in-classes)
};

void TestPrepareMakesTheWayAndSaysMissing(const ScratchTree &tree) {
  Rig rig(tree);
  const auto prepared = rig.files.Prepare(Config());
  CHECK(Holds<Missing>(prepared));
  CHECK(fs::is_directory(rig.Folder()));
}

void TestPrepareGivesTheStampOfAFileThatIsThere(const ScratchTree &tree) {
  Rig rig(tree);
  Put(rig.File(), "hello");
  Chmod(rig.File(), 0644);
  const auto prepared = rig.files.Prepare(Config());
  CHECK(Holds<Stamp>(prepared));
  CHECK(StampIn(prepared).has_value());
  CHECK(StampIn(prepared) == rig.files.StampOf(Config()));
}

void TestPrepareSaysAFileItMovedAsideWasMoved(const ScratchTree &tree) {
  Rig rig(tree);
  fs::create_directories(rig.File());
  const auto prepared = rig.files.Prepare(Config());
  CHECK(Holds<MovedAside>(prepared));
  CHECK(!Exists(rig.File()));
}

void TestPrepareFailsForAMissingRootAndFindsItWhenItComesBack(
    const ScratchTree &tree) {
  Rig rig(tree);
  fs::remove_all(rig.root);
  CHECK(FailedWith(rig.files.Prepare(Config()), ENOENT));
  fs::create_directories(rig.root);
  CHECK(rig.files.Prepare(Config()).has_value());
}

void TestPrepareRemovesALeftoverOfAnyKindAndSpareANeighbour(
    const ScratchTree &tree) {
  Rig rig(tree);
  Put(rig.Staging() / "inside/x", "x");
  Put(rig.root / "org.example.Copy/2/y", "y");
  Put(rig.root / "org.example/2.Copy", "z");
  Put(rig.root / "org.example.new/2/n", "n");
  CHECK(rig.files.Prepare(Config()).has_value());
  CHECK(!Exists(rig.Staging()));
  CHECK(!Exists(rig.root / "org.example.Copy"));
  CHECK(!Exists(rig.root / "org.example/2.Copy"));
  CHECK(Exists(rig.root / "org.example.new/2/n"));
}

void TestReadGivesTheTextAndTheStamp(const ScratchTree &tree) {
  Rig rig(tree);
  Put(rig.File(), "config text\n");
  const auto read = rig.files.Read(Config());
  CHECK(TextOf(read) == "config text\n");
  CHECK(StampOfRead(read) == rig.files.StampOf(Config()));
}

void TestReadStopsOneByteOverTheFileLimit(const ScratchTree &tree) {
  Rig rig(tree);
  Put(rig.File(), std::string(kFileLimit * 2, 'x'));
  const auto read = rig.files.Read(Config());
  CHECK(TextOf(read).size() == kFileLimit + 1);
}

void TestAnythingButARegularFileReadsAsUnreadableWithoutBlocking(
    const ScratchTree &tree) {
  Rig rig(tree);
  fs::create_directories(rig.Folder());
  CHECK(FailedWith(rig.files.Read(Config()), ENOENT));
  ::mkfifo(rig.File().c_str(), 0644);
  CHECK(FailedWith(rig.files.Read(Config()), EINVAL));
  fs::remove(rig.File());
  fs::create_symlink("elsewhere", rig.File());
  CHECK(!rig.files.Read(Config()).has_value());
  fs::remove(rig.File());
  fs::create_directory(rig.File());
  CHECK(FailedWith(rig.files.Read(Config()), EINVAL));
}

void TestReadWithNoRootFails(const ScratchTree &tree) {
  Rig rig(tree);
  fs::remove_all(rig.root);
  CHECK(FailedWith(rig.files.Read(Config()), ENOENT));
}

void TestMoveAsideGivesTheNewNameAndLeavesTheCopy(const ScratchTree &tree) {
  Rig rig(tree);
  Put(rig.File(), "broken");
  const auto moved = rig.files.MoveAside(Config());
  CHECK(moved.value_or("").starts_with("settings.kdl.broken-"));
  CHECK(!Exists(rig.File()));
  CHECK(Slurp(rig.Folder() / moved.value_or("?")) == "broken");
  CHECK(FailedWith(rig.files.MoveAside(Config()), ENOENT));
}

void TestMoveAsideWithNoFolderFails(const ScratchTree &tree) {
  Rig rig(tree);
  CHECK(FailedWith(rig.files.MoveAside(Config()), ENOENT));
}

void TestFindSourceGivesTheNewestRegularFileBelow(const ScratchTree &tree) {
  Rig rig(tree);
  Put(rig.File(1), "one");
  Put(rig.File(3), "three");
  Put(rig.File(4), "four");
  const auto source = rig.files.FindSource(Config(2));
  CHECK(VersionOf(source) == 1);
  CHECK(SourceText(source) == "one");
  const auto above = rig.files.FindSource(Config(4));
  CHECK(VersionOf(above) == 3);
  CHECK(!rig.files.FindSource(Config(1)).has_value());
}

void TestFindSourceIgnoresWhatIsNotARegularFileOrIsReachedThroughALink(
    const ScratchTree &tree) {
  Rig rig(tree);
  Put(rig.File(1), "one");
  // Version 2 is a symlink to a folder with the file, version 3 holds a link
  // to a file, version 4 a folder, version 5 a FIFO.
  Put(rig.root / "elsewhere/settings.kdl", "linked folder");
  fs::create_directory_symlink("../elsewhere", rig.root / "org.example/2");
  Put(rig.root / "target", "linked file");
  fs::create_directories(rig.Folder(3));
  fs::create_symlink("../../../target", rig.File(3));
  fs::create_directories(rig.File(4));
  fs::create_directories(rig.Folder(5));
  ::mkfifo(rig.File(5).c_str(), 0644);
  const auto source = rig.files.FindSource(Config(6));
  CHECK(VersionOf(source) == 1);
  CHECK(SourceText(source) == "one");
}

void TestFindSourceIgnoresNamesThatAreNotVersions(const ScratchTree &tree) {
  Rig rig(tree);
  Put(rig.File(1), "one");
  Put(rig.root / "org.example/01/settings.kdl", "zero one");
  Put(rig.root / "org.example/1.Copy/settings.kdl", "copy");
  Put(rig.root / "org.example/70000/settings.kdl", "huge");
  const auto source = rig.files.FindSource(Config(65535));
  CHECK(VersionOf(source) == 1);
  CHECK(SourceText(source) == "one");
}

void TestFindSourceReadsAnotherOwnersFile(const ScratchTree &tree) {
  Rig rig(tree);
  Put(rig.File(1), "one");
  Chown(rig.File(1), kForeign, kForeign);
  const auto source = rig.files.FindSource(Config(2));
  CHECK(SourceText(source) == "one");
  // And never changes it.
  CHECK(Stat(rig.File(1)).st_uid == kForeign);
}

void TestFindSourceWithNoAppFolderIsNothing(const ScratchTree &tree) {
  Rig rig(tree);
  CHECK(!rig.files.FindSource(Config(2)).has_value());
}

void TestWriteMakesTheFileWhole(const ScratchTree &tree) {
  Rig rig(tree);
  fs::create_directories(rig.Folder());
  const auto stamp = rig.files.Write(Config(), "first\n");
  CHECK(stamp.has_value());
  CHECK(Slurp(rig.File()) == "first\n");
  CHECK(Mode(rig.File()) == 0644);
  CHECK(StampOfWrite(stamp) == rig.files.StampOf(Config()));
}

void TestWriteReplacesTheFileAndLeavesNothingBesideIt(const ScratchTree &tree) {
  Rig rig(tree);
  Put(rig.File(), "first\n");
  CHECK(rig.files.Write(Config(), "second\n").has_value());
  CHECK(Slurp(rig.File()) == "second\n");
  CHECK(!Exists(rig.Staging()));
  CHECK(CountEntries(rig.Folder()) == 1);
}

void TestWriteTakesAFolderOrAFileLeftAtTheStagingName(const ScratchTree &tree) {
  Rig rig(tree);
  fs::create_directories(rig.Folder());
  Put(rig.Staging() / "inside", "x");
  CHECK(rig.files.Write(Config(), "ok").has_value());
  CHECK(Slurp(rig.File()) == "ok");
  CHECK(!Exists(rig.Staging()));
}

void TestWriteFailsWhileTheStagingNameIsStillTaken(const ScratchTree &tree) {
  Rig rig(tree);
  Put(rig.File(), "old");
  fs::path deep = rig.Staging();
  for (int level = 0; level < kRemoveDepth + 2; ++level) {
    deep /= "d";
  }
  Put(deep / "leaf", "x");
  CHECK(FailedWith(rig.files.Write(Config(), "new"), EEXIST));
  CHECK(Slurp(rig.File()) == "old");
}

void TestWriteWithNoVersionFolderFails(const ScratchTree &tree) {
  Rig rig(tree);
  CHECK(FailedWith(rig.files.Write(Config(), "x"), ENOENT));
  CHECK(!Exists(rig.root / "org.example"));
}

void TestStampOfNeedsARegularFileAndRepairsNothing(const ScratchTree &tree) {
  Rig rig(tree);
  CHECK(!rig.files.StampOf(Config()).has_value());
  fs::create_directories(rig.Folder());
  CHECK(!rig.files.StampOf(Config()).has_value());
  fs::create_directory(rig.File());
  CHECK(!rig.files.StampOf(Config()).has_value());
  fs::remove(rig.File());
  fs::create_symlink("elsewhere", rig.File());
  CHECK(!rig.files.StampOf(Config()).has_value());
  CHECK(Exists(rig.File()));
}

void TestStoredNamesAreTheValidConfigNames(const ScratchTree &tree) {
  Rig rig(tree);
  Put(rig.File(2, "alpha"), "a");
  Put(rig.File(2, "app-settings"), "b");
  Put(rig.Folder() / "alpha.kdl.new", "leftover");
  Put(rig.Folder() / ".kdl", "no name");
  Put(rig.Folder() / "Upper.kdl", "bad name");
  Put(rig.Folder() / "alpha.kdl.broken-20260101T000000Z", "aside");
  Put(rig.Folder() / "notes.txt", "other");
  std::vector<std::string> names = rig.files.StoredNames(Config());
  std::ranges::sort(names);
  CHECK((names == std::vector<std::string>{"alpha", "app-settings"}));
  CHECK(rig.files.StoredNames(Config(9)).empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestPrepareMakesTheWayAndSaysMissing,
       TestPrepareGivesTheStampOfAFileThatIsThere,
       TestPrepareSaysAFileItMovedAsideWasMoved,
       TestPrepareFailsForAMissingRootAndFindsItWhenItComesBack,
       TestPrepareRemovesALeftoverOfAnyKindAndSpareANeighbour,
       TestReadGivesTheTextAndTheStamp,
       TestReadStopsOneByteOverTheFileLimit,
       TestAnythingButARegularFileReadsAsUnreadableWithoutBlocking,
       TestReadWithNoRootFails,
       TestMoveAsideGivesTheNewNameAndLeavesTheCopy,
       TestMoveAsideWithNoFolderFails,
       TestFindSourceGivesTheNewestRegularFileBelow,
       TestFindSourceIgnoresWhatIsNotARegularFileOrIsReachedThroughALink,
       TestFindSourceIgnoresNamesThatAreNotVersions,
       TestFindSourceReadsAnotherOwnersFile,
       TestFindSourceWithNoAppFolderIsNothing,
       TestWriteMakesTheFileWhole,
       TestWriteReplacesTheFileAndLeavesNothingBesideIt,
       TestWriteTakesAFolderOrAFileLeftAtTheStagingName,
       TestWriteFailsWhileTheStagingNameIsStillTaken,
       TestWriteWithNoVersionFolderFails,
       TestStampOfNeedsARegularFileAndRepairsNothing,
       TestStoredNamesAreTheValidConfigNames});
  return check_status();
}
