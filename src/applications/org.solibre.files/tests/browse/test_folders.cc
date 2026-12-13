// Covers: desktop R54, R56
//
// The entries of a real folder, read with no symlink followed: each kind, the
// stop after 10,001 entries counted before any filter, a folder that can't be
// read, and the home folder's path.
#include "browse/sys/folders.h"

#include <cerrno>
#include <cstddef>
#include <expected>
#include <map>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "browse/core/files_ports.h"

// The counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::files::Entry;
using solibre::files::FilesBundleFolder;
using solibre::files::HomeFolder;
using solibre::files::Kind;
using solibre::files::kMostEntries;
using solibre::files::SysFolders;
using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

using Result = std::expected<std::vector<Entry>, int>;

// The entries by name, so a test reads one without the file system's order.
std::map<std::string, Entry> ByName(const Result &result) {
  std::map<std::string, Entry> named;
  if (result) {
    for (const Entry &entry : *result) {
      named[entry.name] = entry;
    }
  }
  return named;
}

// The entry of that name, or a blank one, so a missing entry fails the checks
// on it rather than ending the test.
Entry Named(const std::map<std::string, Entry> &named,
            const std::string &name) {
  const auto found = named.find(name);
  return found == named.end() ? Entry{"missing", Kind::kOther, 0}
                              : found->second;
}

void TestEachKindOfEntryIsTold(const ScratchTree &tree) {
  tree.File("a.txt");
  tree.Dir("folder");
  tree.Fifo("fifo");
  tree.Link("to-folder", "folder");
  tree.Link("to-file", "a.txt");
  tree.Link("dangling", "nowhere");
  SysFolders folders;

  const auto named = ByName(folders.Read(tree.Root()));

  Expect(named.size() == 6);
  Expect(Named(named, "a.txt").kind == Kind::kDocument);
  Expect(Named(named, "a.txt").size == 1);
  Expect(Named(named, "folder").kind == Kind::kFolder);
  Expect(Named(named, "fifo").kind == Kind::kOther);
  // A link is a link, never followed, whatever it points to.
  Expect(Named(named, "to-folder").kind == Kind::kLink);
  Expect(Named(named, "to-file").kind == Kind::kLink);
  Expect(Named(named, "dangling").kind == Kind::kLink);
}

void TestDotNamesAreGivenButNotDotAndDotDot(const ScratchTree &tree) {
  tree.File(".hidden");
  tree.File("shown");
  SysFolders folders;

  const auto named = ByName(folders.Read(tree.Root()));

  Expect(named.size() == 2);
  Expect(named.count(".hidden") == 1);
  Expect(!named.contains("."));
  Expect(!named.contains(".."));
}

void TestAnEmptyFolderGivesNoEntries(const ScratchTree &tree) {
  tree.Dir("empty");
  SysFolders folders;

  const Result result = folders.Read(tree.Root() + "/empty");

  Expect(result.has_value());
  Expect(result && result->empty());
}

// Makes `count` files, every tenth with a dot name.
void MakeFiles(const ScratchTree &tree, std::size_t count) {
  for (std::size_t each = 0; each < count; ++each) {
    tree.File((each % 10 == 0 ? ".f" : "f") + std::to_string(each));
  }
}

void TestExactly10000EntriesAreAllGiven(const ScratchTree &tree) {
  MakeFiles(tree, kMostEntries);
  SysFolders folders;

  const Result result = folders.Read(tree.Root());

  Expect(result && result->size() == kMostEntries);
}

void TestItStopsAfter10001EntriesCountedBeforeAnyFilter(
    const ScratchTree &tree) {
  MakeFiles(tree, kMostEntries + 100);
  SysFolders folders;

  const Result result = folders.Read(tree.Root());

  // One more than the cap, dot names among them, not 10,000 shown names.
  Expect(result && result->size() == kMostEntries + 1);
}

void TestAMissingFolderGivesItsErrno(const ScratchTree &tree) {
  SysFolders folders;

  const Result result = folders.Read(tree.Root() + "/missing");

  Expect(!result.has_value());
  Expect(!result && result.error() == ENOENT);
}

void TestADocumentIsNotAFolder(const ScratchTree &tree) {
  tree.File("a.txt");
  SysFolders folders;

  const Result result = folders.Read(tree.Root() + "/a.txt");

  Expect(!result && result.error() == ENOTDIR);
}

void TestALinkToAFolderIsNotFollowed(const ScratchTree &tree) {
  tree.Dir("folder");
  tree.File("folder/inside");
  tree.Link("to-folder", "folder");
  SysFolders folders;

  const Result result = folders.Read(tree.Root() + "/to-folder");

  Expect(!result.has_value());
  Expect(!result && result.error() == ENOTDIR);
}

void TestTheHomeFolderIsUsersAndTheBuiltInUser(const ScratchTree &tree) {
  static_cast<void>(tree);

  Expect(HomeFolder() == std::string("/users/") + SOLIBRE_BUILT_IN_USER);
}

// Covers: text-editor R18, R31: Files' bundle folder, whose icons Text Editor's
// Save and Open windows show.
void TestFilesBundleFolderIsFilesAppInTheCurrentApplications(
    const ScratchTree &tree) {
  static_cast<void>(tree);

  Expect(FilesBundleFolder() == "/system/current/applications/files.app");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestEachKindOfEntryIsTold, TestDotNamesAreGivenButNotDotAndDotDot,
       TestAnEmptyFolderGivesNoEntries, TestExactly10000EntriesAreAllGiven,
       TestItStopsAfter10001EntriesCountedBeforeAnyFilter,
       TestAMissingFolderGivesItsErrno, TestADocumentIsNotAFolder,
       TestALinkToAFolderIsNotFollowed,
       TestTheHomeFolderIsUsersAndTheBuiltInUser,
       TestFilesBundleFolderIsFilesAppInTheCurrentApplications});
  return check_status();
}
