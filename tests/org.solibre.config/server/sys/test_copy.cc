// Covers: config-server R24
//
// R24's copy of a file or a folder, and the removal of a folder to the
// spec's depth, over scratch trees.
#include "server/sys/copy.h"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <filesystem>
#include <string>

#include "../../../support/check.h"
#include "../../../support/cxx/failed_with.h"
#include "../../../support/cxx/scratch_tree.h"
#include "files.h"
#include "kit/unique_fd.h"
#include "server/core/document.h"

// The sizes, modes and ids below are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace fs = std::filesystem;

using solibre::config::CopyFile;
using solibre::config::CopyFolder;
using solibre::config::kCopyDepth;
using solibre::config::kCopyEntries;
using solibre::config::kFileLimit;
using solibre::config::kRemoveDepth;
using solibre::config::RemoveTree;
using solibre::config::testing::Chmod;
using solibre::config::testing::Chown;
using solibre::config::testing::CountEntries;
using solibre::config::testing::Exists;
using solibre::config::testing::Mode;
using solibre::config::testing::OpenDir;
using solibre::config::testing::Put;
using solibre::config::testing::Slurp;
using solibre::config::testing::Stat;
using solibre::kit::UniqueFd;
using solibre::testing::FailedWith;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

constexpr uid_t kForeign = 4242;

// A chain of `levels` folders named d below `top`, with a file in the
// deepest.
void Chain(const fs::path &top, int levels) {
  fs::path at = top;
  for (int level = 0; level < levels; ++level) {
    at /= "d";
  }
  Put(at / "leaf", "x");
}

void TestAFileIsCopiedWithTheCallersOwnerAndMode0644(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "from/file", "hello");
  Chmod(root / "from/file", 0000);
  Chown(root / "from/file", kForeign, kForeign);
  const UniqueFd from = OpenDir(root / "from");
  CHECK(CopyFile(from.Get(), "file", from.Get(), "copy").has_value());
  CHECK(Slurp(root / "from/copy") == "hello");
  CHECK(Mode(root / "from/copy") == 0644);
  CHECK(Stat(root / "from/copy").st_uid == ::geteuid());
  CHECK(Stat(root / "from/copy").st_gid == ::getegid());
  // The source is as it was.
  CHECK(Stat(root / "from/file").st_uid == kForeign);
}

void TestACopyNeverReplacesATakenName(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "from/file", "new");
  Put(root / "from/copy", "taken");
  const UniqueFd from = OpenDir(root / "from");
  CHECK(FailedWith(CopyFile(from.Get(), "file", from.Get(), "copy"), EEXIST));
  CHECK(Slurp(root / "from/copy") == "taken");
}

void TestAFileThatIsNotRegularLeavesNothing(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  tree.Fifo("from/pipe");
  tree.Link("from/link", "/etc/hostname");
  tree.Dir("from/folder");
  const UniqueFd from = OpenDir(root / "from");
  for (const char *name : {"pipe", "link", "folder", "missing"}) {
    CHECK(!CopyFile(from.Get(), name, from.Get(), "copy").has_value());
    CHECK(!Exists(root / "from/copy"));
  }
}

void TestACopyReadsAtMostTheFileLimitAndOneByte(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "from/limit", std::string(kFileLimit, 'x'));
  Put(root / "from/over", std::string(kFileLimit + 1, 'x'));
  const UniqueFd from = OpenDir(root / "from");
  CHECK(CopyFile(from.Get(), "limit", from.Get(), "copy").has_value());
  CHECK(Slurp(root / "from/copy").size() == kFileLimit);
  // The copy reads at most the limit and one byte, so a file that grew past
  // it since it was looked at is refused too, and nothing is left.
  CHECK(FailedWith(CopyFile(from.Get(), "over", from.Get(), "other"), EFBIG));
  CHECK(!Exists(root / "from/other"));
}

void TestAFolderIsCopiedWithItsFoldersAndFiles(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "from/old/a.kdl", "a");
  Put(root / "from/old/sub/deep/b.kdl", "b");
  tree.Dir("from/old/empty");
  const UniqueFd from = OpenDir(root / "from");
  CHECK(CopyFolder(from.Get(), "old", from.Get(), "new").has_value());
  CHECK(Slurp(root / "from/new/a.kdl") == "a");
  CHECK(Slurp(root / "from/new/sub/deep/b.kdl") == "b");
  CHECK(fs::is_directory(root / "from/new/empty"));
}

void TestACopyHasTheModesOfOwnersAndModesAndTheCallersIds(
    const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "from/old/a.kdl", "a");
  Put(root / "from/old/sub/deep/b.kdl", "b");
  Chmod(root / "from/old", 0777);
  Chmod(root / "from/old/sub", 0700);
  Chmod(root / "from/old/a.kdl", 0000);
  Chown(root / "from/old", kForeign, kForeign);
  Chown(root / "from/old/sub/deep/b.kdl", kForeign, kForeign);
  const UniqueFd from = OpenDir(root / "from");
  CHECK(CopyFolder(from.Get(), "old", from.Get(), "new").has_value());
  CHECK(Mode(root / "from/new") == 0755);
  CHECK(Mode(root / "from/new/sub") == 0755);
  CHECK(Mode(root / "from/new/a.kdl") == 0644);
  CHECK(Stat(root / "from/new").st_uid == ::geteuid());
  CHECK(Stat(root / "from/new/sub/deep/b.kdl").st_uid == ::geteuid());
  // The old folder is as it was.
  CHECK(Mode(root / "from/old") == 0777);
}

void TestWhatItCannotCopyStaysBehind(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "from/old/kept", "k");
  Put(root / "from/old/huge", std::string(kFileLimit + 1, 'h'));
  Put(root / "from/old/limit", std::string(kFileLimit, 'l'));
  Put(root / "from/target", "t");
  tree.Link("from/old/link", "../target");
  tree.Link("from/old/dir-link", "..");
  tree.Fifo("from/old/pipe");
  const UniqueFd from = OpenDir(root / "from");
  CHECK(CopyFolder(from.Get(), "old", from.Get(), "new").has_value());
  CHECK(Exists(root / "from/new/kept"));
  CHECK(Exists(root / "from/new/limit"));
  CHECK(!Exists(root / "from/new/huge"));
  for (const char *name : {"link", "dir-link", "pipe", "huge"}) {
    // Left in the old folder, not taken.
    CHECK(Exists(root / "from/old" / name));
    CHECK(!Exists(root / "from/new" / name));
  }
}

void TestTheCopyGoesSixteenFoldersDeepCountingTheFirst(
    const ScratchTree &tree) {
  const fs::path root = tree.Root();
  // The old folder is level 1, and holds a chain of 16 more.
  fs::path at = root / "from/old";
  for (int level = 1; level <= kCopyDepth + 1; ++level) {
    Put(at / "file", std::to_string(level));
    at /= "d";
  }
  const UniqueFd from = OpenDir(root / "from");
  CHECK(CopyFolder(from.Get(), "old", from.Get(), "new").has_value());
  fs::path copy = root / "from/new";
  for (int level = 1; level <= kCopyDepth; ++level) {
    CHECK(Slurp(copy / "file") == std::to_string(level));
    copy /= "d";
  }
  // The 17th folder isn't taken, and nor is anything in it.
  CHECK(!Exists(copy));
}

void TestAtMost1024EntriesAreCopiedFoldersAndFilesTogether(
    const ScratchTree &tree) {
  const fs::path root = tree.Root();
  for (int index = 0; index < 1100; ++index) {
    Put(root / "from/old" / ("f" + std::to_string(index)), "x");
  }
  for (int index = 0; index < 50; ++index) {
    tree.Dir("from/old/d" + std::to_string(index));
  }
  const UniqueFd from = OpenDir(root / "from");
  CHECK(CopyFolder(from.Get(), "old", from.Get(), "new").has_value());
  CHECK(CountEntries(root / "from/new") == kCopyEntries);
}

void TestATakenStagingNameFailsAndIsLeftAlone(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "from/old/a", "a");
  Put(root / "from/new/mine", "m");
  const UniqueFd from = OpenDir(root / "from");
  CHECK(FailedWith(CopyFolder(from.Get(), "old", from.Get(), "new"), EEXIST));
  CHECK(Slurp(root / "from/new/mine") == "m");
  CHECK(!Exists(root / "from/new/a"));
}

void TestAFolderThatIsGoneIsCopiedEmpty(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  tree.Dir("from");
  const UniqueFd from = OpenDir(root / "from");
  CHECK(CopyFolder(from.Get(), "gone", from.Get(), "new").has_value());
  CHECK(fs::is_directory(root / "from/new"));
  CHECK(CountEntries(root / "from/new") == 0);
}

void TestARemovalTakesAFileAFolderAndALinkNotWhatItPointsTo(
    const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "d/file", "f");
  Put(root / "d/tree/a/b/c", "c");
  Put(root / "outside/keep", "k");
  tree.Link("d/tree/a/out", "../../../outside");
  tree.Link("d/link", "../outside/keep");
  const UniqueFd folder = OpenDir(root / "d");
  RemoveTree(folder.Get(), "file");
  RemoveTree(folder.Get(), "tree");
  RemoveTree(folder.Get(), "link");
  RemoveTree(folder.Get(), "missing");
  CHECK(CountEntries(root / "d") == 0);
  CHECK(Slurp(root / "outside/keep") == "k");
}

void TestARemovalTakesAFolderWithManyEntries(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  for (int index = 0; index < 1500; ++index) {
    Put(root / "d/big" / ("f" + std::to_string(index)), "x");
  }
  const UniqueFd folder = OpenDir(root / "d");
  RemoveTree(folder.Get(), "big");
  CHECK(CountEntries(root / "d") == 0);
}

void TestARemovalGoesSixtyFourLevelsDeep(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  // The removed folder is the first level, so 63 below it, and a file in the
  // 64th, are all taken.
  Chain(root / "d/exact", kRemoveDepth - 1);
  const UniqueFd folder = OpenDir(root / "d");
  RemoveTree(folder.Get(), "exact");
  CHECK(!Exists(root / "d/exact"));
}

void TestARemnantPastSixtyFourLevelsStays(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Chain(root / "d/deep", kRemoveDepth + 2);
  const UniqueFd folder = OpenDir(root / "d");
  RemoveTree(folder.Get(), "deep");
  CHECK(Exists(root / "d/deep"));
  // What is left is the deepest part, down to its file.
  fs::path at = root / "d/deep";
  while (Exists(at / "d")) {
    at /= "d";
  }
  CHECK(Exists(at / "leaf"));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestAFileIsCopiedWithTheCallersOwnerAndMode0644,
       TestACopyNeverReplacesATakenName, TestAFileThatIsNotRegularLeavesNothing,
       TestACopyReadsAtMostTheFileLimitAndOneByte,
       TestAFolderIsCopiedWithItsFoldersAndFiles,
       TestACopyHasTheModesOfOwnersAndModesAndTheCallersIds,
       TestWhatItCannotCopyStaysBehind,
       TestTheCopyGoesSixteenFoldersDeepCountingTheFirst,
       TestAtMost1024EntriesAreCopiedFoldersAndFilesTogether,
       TestATakenStagingNameFailsAndIsLeftAlone,
       TestAFolderThatIsGoneIsCopiedEmpty,
       TestARemovalTakesAFileAFolderAndALinkNotWhatItPointsTo,
       TestARemovalTakesAFolderWithManyEntries,
       TestARemovalGoesSixtyFourLevelsDeep,
       TestARemnantPastSixtyFourLevelsStays});
  return check_status();
}
