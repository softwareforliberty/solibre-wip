// Covers: files-app R3, R4, R5, R6, R10, R11, R12, R13, R15, Q1
//
// Files' file system on a real scratch tree: no link followed at any segment of
// a path, nothing replaced by a move or a copy, a copy that fails leaves none
// of itself, a survey that stops at its limits, a folder's names, the mode of
// a new folder, and `Resolve` as the one call that follows a link.
#include "sys/file_system.h"

#include <sys/stat.h>

#include <algorithm>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "browse/core/files_ports.h"
#include "core/system_ports.h"

// The counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace fs = std::filesystem;
using solibre::files::Privacy;
using solibre::files::SysFileSystem;
using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

std::string In(const ScratchTree &tree, const std::string &relative) {
  return tree.Root() + "/" + relative;
}

std::string ReadAll(const std::string &path) {
  std::ifstream in(path);
  return {std::istreambuf_iterator<char>(in), {}};
}

bool Linked(const std::string &path) { return fs::is_symlink(path); }

void TestDescribeTellsTheEntryItselfNotWhatALinkPointsTo(
    const ScratchTree &tree) {
  tree.File("a.txt");
  tree.Dir("d");
  tree.Link("l", "d");
  SysFileSystem files;

  const auto document = files.Describe(In(tree, "a.txt"));
  const auto folder = files.Describe(In(tree, "d"));
  const auto link = files.Describe(In(tree, "l"));

  Expect(document && document->entry.kind == solibre::files::Kind::kDocument);
  Expect(document && document->entry.size == 1);
  Expect(folder && folder->entry.kind == solibre::files::Kind::kFolder);
  Expect(link && link->entry.kind == solibre::files::Kind::kLink);
  Expect(document && folder && document->identity.inode != 0 &&
         !(document->identity == folder->identity));
  Expect(!files.Describe(In(tree, "missing")).has_value());
  Expect(files.Describe(In(tree, "missing")).error() == ENOENT);
  Expect(files.Exists(In(tree, "a.txt")));
  Expect(!files.Exists(In(tree, "missing")));
}

void TestNoLinkIsFollowedAtAnySegmentOfAPath(const ScratchTree &tree) {
  tree.Dir("real");
  tree.File("real/inner.txt");
  tree.Link("door", "real");
  SysFileSystem files;

  Expect(!files.Describe(In(tree, "door/inner.txt")).has_value());
  Expect(!files.Exists(In(tree, "door/inner.txt")));
  Expect(!files.Names(In(tree, "door"), 10).has_value());
  Expect(!files.MakeFolder(In(tree, "door/made"), Privacy::kShared));
  Expect(!fs::exists(In(tree, "real/made")));
  Expect(!files.RemoveTree(In(tree, "door/inner.txt")));
  Expect(fs::exists(In(tree, "real/inner.txt")));
  Expect(!files.Move(In(tree, "door/inner.txt"), In(tree, "moved")));
  Expect(!files.Copy(In(tree, "door/inner.txt"), In(tree, "copied")));
  Expect(!files.Survey(In(tree, "door/inner.txt"), 100, 100));
}

void TestNamesGivesTheEntriesWithoutDotNamesUpToTheLimit(
    const ScratchTree &tree) {
  tree.File("f/a");
  tree.File("f/b");
  tree.File("f/c");
  tree.Dir("empty");
  SysFileSystem files;

  auto all = files.Names(In(tree, "f"), 10);
  Expect(all.has_value());
  if (all) {
    std::ranges::sort(*all);
    Expect(*all == (std::vector<std::string>{"a", "b", "c"}));
  }
  const auto some = files.Names(In(tree, "f"), 2);
  Expect(some && some->size() == 2);
  const auto none = files.Names(In(tree, "empty"), 10);
  Expect(none && none->empty());
  const auto missing = files.Names(In(tree, "nope"), 10);
  Expect(!missing && missing.error() == ENOENT);
}

void TestMakeFolderMakesItPrivateOrSharedAndNeverOverAnEntry(
    const ScratchTree &tree) {
  SysFileSystem files;
  const mode_t before = ::umask(022);

  Expect(files.MakeFolder(In(tree, "shared"), Privacy::kShared).has_value());
  Expect(files.MakeFolder(In(tree, "private"), Privacy::kPrivate).has_value());

  struct stat shared {};
  struct stat priv {};
  Expect(::stat(In(tree, "shared").c_str(), &shared) == 0);
  Expect(::stat(In(tree, "private").c_str(), &priv) == 0);
  Expect((shared.st_mode & 0777) == 0755);
  Expect((priv.st_mode & 0777) == 0700);
  const auto again = files.MakeFolder(In(tree, "shared"), Privacy::kShared);
  Expect(!again && again.error() == EEXIST);
  const auto no_parent = files.MakeFolder(In(tree, "x/y"), Privacy::kShared);
  Expect(!no_parent && no_parent.error() == ENOENT);
  ::umask(before);
}

void TestMoveNeverReplacesWhatIsThere(const ScratchTree &tree) {
  tree.File("from");
  tree.File("taken");
  tree.Dir("d");
  SysFileSystem files;

  const auto refused = files.Move(In(tree, "from"), In(tree, "taken"));
  const auto into_folder = files.Move(In(tree, "from"), In(tree, "d"));

  Expect(!refused && refused.error() == EEXIST);
  Expect(!into_folder && into_folder.error() == EEXIST);
  Expect(fs::exists(In(tree, "from")));
  Expect(files.Move(In(tree, "from"), In(tree, "free")).has_value());
  Expect(!fs::exists(In(tree, "from")) && fs::exists(In(tree, "free")));
  const auto gone = files.Move(In(tree, "from"), In(tree, "other"));
  Expect(!gone && gone.error() == ENOENT);
}

void TestMoveKeepsALinkAsALink(const ScratchTree &tree) {
  tree.Dir("real");
  tree.Link("l", "real");
  SysFileSystem files;

  Expect(files.Move(In(tree, "l"), In(tree, "m")).has_value());

  Expect(Linked(In(tree, "m")) && !fs::exists(In(tree, "l")));
  Expect(fs::exists(In(tree, "real")));
}

void TestRemoveEmptyFolderRemovesOnlyAnEmptyFolder(const ScratchTree &tree) {
  tree.Dir("empty");
  tree.File("full/x");
  tree.File("doc");
  SysFileSystem files;

  Expect(files.RemoveEmptyFolder(In(tree, "empty")).has_value());
  Expect(!fs::exists(In(tree, "empty")));
  const auto full = files.RemoveEmptyFolder(In(tree, "full"));
  Expect(!full && full.error() == ENOTEMPTY);
  Expect(!files.RemoveEmptyFolder(In(tree, "doc")).has_value());
  Expect(fs::exists(In(tree, "doc")));
}

void TestRemoveTreeRemovesTheEntryAndWhatIsInIt(const ScratchTree &tree) {
  tree.File("t/a/b/c.txt");
  tree.File("t/d.txt");
  tree.Link("t/l", "a");
  tree.Dir("outside");
  tree.File("outside/keep");
  tree.Link("t/out", In(tree, "outside"));
  SysFileSystem files;

  Expect(files.RemoveTree(In(tree, "t")).has_value());

  Expect(!fs::exists(In(tree, "t")));
  Expect(fs::exists(In(tree, "outside/keep")));
  const auto again = files.RemoveTree(In(tree, "t"));
  Expect(!again && again.error() == ENOENT);
}

void TestRemoveTreeRemovesALinkAndNotItsTarget(const ScratchTree &tree) {
  tree.File("target/x");
  tree.Link("l", "target");
  SysFileSystem files;

  Expect(files.RemoveTree(In(tree, "l")).has_value());

  Expect(!Linked(In(tree, "l")) && fs::exists(In(tree, "target/x")));
}

void TestSurveyCountsEntriesAndBytesOfATree(const ScratchTree &tree) {
  tree.File("s/a");
  tree.File("s/b/c");
  tree.Link("s/l", "a");
  SysFileSystem files;

  const auto survey = files.Survey(In(tree, "s"), 1000, 1000);

  Expect(survey.has_value());
  if (survey) {
    Expect(survey->entries == 5);
    Expect(survey->bytes == 2);
    Expect(!survey->special && !survey->over);
  }
}

void TestSurveyStopsPastItsLimits(const ScratchTree &tree) {
  for (int at = 0; at < 20; ++at) {
    tree.File("many/f" + std::to_string(at));
  }
  SysFileSystem files;

  const auto by_entries = files.Survey(In(tree, "many"), 1000, 5);
  const auto by_bytes = files.Survey(In(tree, "many"), 3, 1000);

  Expect(by_entries && by_entries->over);
  Expect(by_bytes && by_bytes->over);
  Expect(by_entries && by_entries->entries <= 7);
}

void TestSurveyFindsASpecialFile(const ScratchTree &tree) {
  tree.File("s/a");
  tree.Fifo("s/pipe");
  SysFileSystem files;

  const auto survey = files.Survey(In(tree, "s"), 1000, 1000);

  Expect(survey && survey->special);
}

void TestCopyMakesADocumentWithItsBytesAndMode(const ScratchTree &tree) {
  tree.File("doc");
  tree.SetMode("doc", fs::perms::owner_read | fs::perms::owner_write |
                          fs::perms::group_read);
  SysFileSystem files;

  Expect(files.Copy(In(tree, "doc"), In(tree, "doc copy")).has_value());

  Expect(ReadAll(In(tree, "doc copy")) == "x");
  struct stat info {};
  Expect(::stat(In(tree, "doc copy").c_str(), &info) == 0);
  Expect((info.st_mode & 0777) == 0640);
  Expect(fs::exists(In(tree, "doc")));
}

void TestCopyMakesAFolderWithEverythingInIt(const ScratchTree &tree) {
  tree.File("src/a");
  tree.File("src/sub/b");
  tree.Dir("src/empty");
  SysFileSystem files;

  Expect(files.Copy(In(tree, "src"), In(tree, "dst")).has_value());

  Expect(fs::exists(In(tree, "dst/a")) && fs::exists(In(tree, "dst/sub/b")));
  Expect(fs::is_directory(In(tree, "dst/empty")));
}

void TestCopyKeepsALinkAsALinkAndFollowsNone(const ScratchTree &tree) {
  tree.File("target/x");
  tree.Link("src/l", "../target");
  SysFileSystem files;

  Expect(files.Copy(In(tree, "src"), In(tree, "dst")).has_value());

  Expect(Linked(In(tree, "dst/l")));
  Expect(fs::read_symlink(In(tree, "dst/l")) == fs::path("../target"));
  Expect(!fs::is_directory(In(tree, "dst")) || !fs::exists(In(tree, "dst/x")));
}

void TestCopyReplacesNothingAndLeavesWhatIsThere(const ScratchTree &tree) {
  tree.File("doc");
  tree.File("taken");
  tree.Dir("d");
  tree.File("d/keep");
  SysFileSystem files;

  const auto onto_document = files.Copy(In(tree, "doc"), In(tree, "taken"));
  const auto onto_folder = files.Copy(In(tree, "doc"), In(tree, "d"));

  Expect(!onto_document && onto_document.error() == EEXIST);
  Expect(!onto_folder && onto_folder.error() == EEXIST);
  Expect(fs::exists(In(tree, "taken")) && fs::exists(In(tree, "d/keep")));
}

void TestAFailedCopyLeavesNoPartOfItself(const ScratchTree &tree) {
  tree.File("src/a");
  tree.File("src/z/inner");
  tree.Fifo("src/z/pipe");
  SysFileSystem files;

  const auto copied = files.Copy(In(tree, "src"), In(tree, "dst"));

  Expect(!copied.has_value());
  Expect(!fs::exists(In(tree, "dst")));
  Expect(fs::exists(In(tree, "src/a")));
}

void TestACopyOfAMissingEntryLeavesNothing(const ScratchTree &tree) {
  SysFileSystem files;

  const auto copied = files.Copy(In(tree, "missing"), In(tree, "dst"));

  Expect(!copied && copied.error() == ENOENT);
  Expect(!fs::exists(In(tree, "dst")));
}

void TestResolveFollowsLinksAndGivesTheRealPath(const ScratchTree &tree) {
  tree.File("real/a");
  tree.Link("door", "real");
  SysFileSystem files;

  const auto resolved = files.Resolve(In(tree, "door"));

  Expect(resolved && *resolved == fs::canonical(In(tree, "real")).string());
  const auto missing = files.Resolve(In(tree, "nope"));
  Expect(!missing && missing.error() == ENOENT);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestDescribeTellsTheEntryItselfNotWhatALinkPointsTo,
       TestNoLinkIsFollowedAtAnySegmentOfAPath,
       TestNamesGivesTheEntriesWithoutDotNamesUpToTheLimit,
       TestMakeFolderMakesItPrivateOrSharedAndNeverOverAnEntry,
       TestMoveNeverReplacesWhatIsThere, TestMoveKeepsALinkAsALink,
       TestRemoveEmptyFolderRemovesOnlyAnEmptyFolder,
       TestRemoveTreeRemovesTheEntryAndWhatIsInIt,
       TestRemoveTreeRemovesALinkAndNotItsTarget,
       TestSurveyCountsEntriesAndBytesOfATree, TestSurveyStopsPastItsLimits,
       TestSurveyFindsASpecialFile, TestCopyMakesADocumentWithItsBytesAndMode,
       TestCopyMakesAFolderWithEverythingInIt,
       TestCopyKeepsALinkAsALinkAndFollowsNone,
       TestCopyReplacesNothingAndLeavesWhatIsThere,
       TestAFailedCopyLeavesNoPartOfItself,
       TestACopyOfAMissingEntryLeavesNothing,
       TestResolveFollowsLinksAndGivesTheRealPath});
  return check_status();
}
