// Covers: file-tracking R26, R27
//
// The recent store over a real folder: the list read back, the folders made
// 0700 and the file 0600, no link followed, only a regular file of at most
// 64 KiB read, a folder of another owner refused, and the state folder's
// path and the edition id of a command line.
#include "sys/system_recent_store.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"

// The modes and sizes are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace fs = std::filesystem;
using solibre::appframework::detail::EditionInFile;
using solibre::appframework::detail::StateFolder;
using solibre::appframework::detail::SystemRecentStore;
using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

using Paths = std::vector<std::string>;

// R26: the most bytes of the file that are read.
constexpr std::size_t kMostFileBytes = std::size_t{64} * 1024;

mode_t ModeOf(const std::string &path) {
  struct stat info {};
  Expect(::stat(path.c_str(), &info) == 0);
  return info.st_mode & 07777;
}

// jscpd:ignore-start (the save test reads and writes files the same way)
std::string Contents(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void Write(const std::string &path, const std::string &bytes) {
  std::ofstream(path, std::ios::binary) << bytes;
}
// jscpd:ignore-end

SystemRecentStore StoreIn(const ScratchTree &tree,
                          const std::string &relative) {
  return {tree.Root() + "/" + relative, ::geteuid()};
}

std::vector<std::string> NamesIn(const std::string &folder) {
  std::vector<std::string> names;
  std::error_code error;
  for (const auto &entry : fs::directory_iterator(folder, error)) {
    names.push_back(entry.path().filename().string());
  }
  return names;
}

void TestWhatIsStoredIsLoaded(const ScratchTree &tree) {
  SystemRecentStore store = StoreIn(tree, "state");

  Expect(store.Store({"/b", "/a"}));

  Expect(store.Load() == (Paths{"/b", "/a"}));
}

void TestNothingIsLoadedFromAFolderThatIsNotThere(const ScratchTree &tree) {
  SystemRecentStore store = StoreIn(tree, "missing/state");

  Expect(store.Load().empty());
  Expect(!fs::exists(tree.Root() + "/missing"));
}

void TestEveryMissingFolderIsMadeMode0700TheLastToo(const ScratchTree &tree) {
  SystemRecentStore store = StoreIn(tree, "one/two/three");

  Expect(store.Store({"/a"}));

  Expect(ModeOf(tree.Root() + "/one") == 0700);
  Expect(ModeOf(tree.Root() + "/one/two") == 0700);
  Expect(ModeOf(tree.Root() + "/one/two/three") == 0700);
}

void TestAFolderThatIsThereKeepsItsMode(const ScratchTree &tree) {
  tree.Dir("state");
  tree.SetMode("state", fs::perms::owner_all | fs::perms::group_read |
                            fs::perms::group_exec);
  SystemRecentStore store = StoreIn(tree, "state");

  Expect(store.Store({"/a"}));

  Expect(ModeOf(tree.Root() + "/state") == 0750);
}

void TestTheFileIsMode0600AndNoTemporaryIsLeft(const ScratchTree &tree) {
  SystemRecentStore store = StoreIn(tree, "state");

  Expect(store.Store({"/a"}));

  Expect(ModeOf(tree.Root() + "/state/recent.kdl") == 0600);
  Expect(NamesIn(tree.Root() + "/state") == Paths{"recent.kdl"});
}

void TestAStoreReplacesTheWholeList(const ScratchTree &tree) {
  SystemRecentStore store = StoreIn(tree, "state");
  Expect(store.Store({"/a", "/b"}));

  Expect(store.Store({"/c"}));

  Expect(store.Load() == Paths{"/c"});
}

void TestAListThatCannotBeWrittenLeavesTheOldFile(const ScratchTree &tree) {
  SystemRecentStore store = StoreIn(tree, "state");
  Expect(store.Store({"/a"}));

  Expect(!store.Store({"/not-utf8-\xff"}));

  Expect(store.Load() == Paths{"/a"});
  Expect(NamesIn(tree.Root() + "/state") == Paths{"recent.kdl"});
}

void TestAFolderThatIsALinkIsNeverFollowed(const ScratchTree &tree) {
  tree.Dir("elsewhere");
  Write(tree.Root() + "/elsewhere/recent.kdl", "document \"/a\"\n");
  tree.Link("state", tree.Root() + "/elsewhere");
  SystemRecentStore store = StoreIn(tree, "state");

  Expect(store.Load().empty());
  Expect(!store.Store({"/b"}));
  Expect(Contents(tree.Root() + "/elsewhere/recent.kdl") ==
         "document \"/a\"\n");
}

void TestAFileThatIsALinkIsNeverFollowed(const ScratchTree &tree) {
  tree.Dir("state");
  Write(tree.Root() + "/other.kdl", "document \"/a\"\n");
  tree.Link("state/recent.kdl", tree.Root() + "/other.kdl");
  SystemRecentStore store = StoreIn(tree, "state");

  Expect(store.Load().empty());
}

void TestAFileThatIsNotRegularIsNotReadAndNeverBlocks(const ScratchTree &tree) {
  tree.Dir("state");
  tree.Fifo("state/recent.kdl");
  SystemRecentStore store = StoreIn(tree, "state");

  Expect(store.Load().empty());
}

void TestAFileOverSixtyFourKibIsNotRead(const ScratchTree &tree) {
  tree.Dir("state");
  std::string text = "document \"/a\"\n";
  text.append(kMostFileBytes + 1, '\n');
  Write(tree.Root() + "/state/recent.kdl", text);
  SystemRecentStore store = StoreIn(tree, "state");

  Expect(store.Load().empty());
}

void TestAFolderOfAnotherOwnerIsNeitherReadNorWritten(const ScratchTree &tree) {
  SystemRecentStore mine = StoreIn(tree, "state");
  Expect(mine.Store({"/a"}));
  SystemRecentStore other(tree.Root() + "/state", ::geteuid() + 1);

  Expect(other.Load().empty());
  Expect(!other.Store({"/b"}));
  Expect(mine.Load() == Paths{"/a"});
}

void TestTheStateFolderIsTheBuiltInUsersEditionFolderOfTheApp(
    const ScratchTree & /*tree*/) {
  Expect(StateFolder("desktop", "org.solibre.text-editor") ==
         "/users/user/library/state/editions/desktop/org.solibre.text-editor");
}

void TestTheEditionIsReadFromACommandLineFile(const ScratchTree &tree) {
  Write(tree.Root() + "/cmdline", "ro quiet solibre.edition=minimal root=/x\n");

  Expect(EditionInFile(tree.Root() + "/cmdline") == "minimal");
}

void TestAMissingCommandLineFileNamesNoEdition(const ScratchTree &tree) {
  Expect(EditionInFile(tree.Root() + "/cmdline").empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestWhatIsStoredIsLoaded, TestNothingIsLoadedFromAFolderThatIsNotThere,
       TestEveryMissingFolderIsMadeMode0700TheLastToo,
       TestAFolderThatIsThereKeepsItsMode,
       TestTheFileIsMode0600AndNoTemporaryIsLeft,
       TestAStoreReplacesTheWholeList,
       TestAListThatCannotBeWrittenLeavesTheOldFile,
       TestAFolderThatIsALinkIsNeverFollowed,
       TestAFileThatIsALinkIsNeverFollowed,
       TestAFileThatIsNotRegularIsNotReadAndNeverBlocks,
       TestAFileOverSixtyFourKibIsNotRead,
       TestAFolderOfAnotherOwnerIsNeitherReadNorWritten,
       TestTheStateFolderIsTheBuiltInUsersEditionFolderOfTheApp,
       TestTheEditionIsReadFromACommandLineFile,
       TestAMissingCommandLineFileNamesNoEdition});
  return check_status();
}
