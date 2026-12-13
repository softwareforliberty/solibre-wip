// Covers: seat-helper-split R5, R35
//
// The folders R35's path rules name, over temporary folders: which descriptors
// are kept at the start, and which folder an open node was in when that folder
// was made after the start (missing then, or removed since, even when a new
// one is made in its place).
#include "sys/sandbox_folders.h"

#include <fcntl.h>
#include <sys/stat.h>

#include <cerrno>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "kit/unique_fd.h"
#include "shared/runtime_layout.h"

namespace {

using solibre::display::FolderMadeLater;
using solibre::display::OpenSandboxFolders;
using solibre::display::SandboxFolders;
using solibre::kit::UniqueFd;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

// The tree's own names: the devices folder, as the helper is given it, and the
// machine runtime folder that holds `seat/`.
constexpr const char *kDevices = "/devs";
constexpr const char *kMachine = "run";

UniqueFd OpenAt(const std::string &path) {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
}

// A tree with both device folders and `seat/`.
void MakeTree(const ScratchTree &tree, bool dri = true, bool input = true) {
  if (dri) {
    tree.Dir("devs/dri");
  }
  if (input) {
    tree.Dir("devs/input");
  }
  tree.Dir(std::string(kMachine) + "/" +
           std::string(solibre::display::kSeatFolder));
}

std::expected<SandboxFolders, int> Open(const ScratchTree &tree) {
  const UniqueFd root = OpenAt(tree.Root());
  const UniqueFd machine = OpenAt(tree.Root() + "/" + kMachine);
  return OpenSandboxFolders(root.Get(), machine.Get(), kDevices);
}

bool IsFolder(const UniqueFd &fd) {
  struct stat info {};
  return fd.Valid() && ::fstat(fd.Get(), &info) == 0 && S_ISDIR(info.st_mode);
}

// Removes the folder at `relative`, which is there.
void Remove(const ScratchTree &tree, const std::string &relative) {
  std::error_code error;
  std::filesystem::remove(tree.Root() + "/" + relative, error);
  CHECK(!error);
}

// Expects `input/` made after the start, and `dri/` not.
void ExpectOnlyInputMadeLater(const SandboxFolders &folders) {
  CHECK(FolderMadeLater(folders, "/devs/input/event3") ==
        std::optional<std::string>("/devs/input"));
  CHECK(!FolderMadeLater(folders, "/devs/dri/card0").has_value());
}

void TestEveryFolderThatIsThereIsKeptOpen(const ScratchTree &tree) {
  MakeTree(tree);
  const auto folders = Open(tree);
  CHECK(folders.has_value());
  if (folders) {
    CHECK(IsFolder(folders->dri));
    CHECK(IsFolder(folders->input));
    CHECK(IsFolder(folders->seat));
  }
}

void TestAMissingDeviceFolderIsLeftOut(const ScratchTree &tree) {
  MakeTree(tree, true, false);
  const auto folders = Open(tree);
  CHECK(folders.has_value());
  if (folders) {
    CHECK(folders->dri.Valid());
    CHECK(!folders->input.Valid());
    CHECK(folders->seat.Valid());
  }
}

void TestAMissingSeatFolderIsTheErrno(const ScratchTree &tree) {
  tree.Dir("devs/dri");
  tree.Dir(kMachine);
  const auto folders = Open(tree);
  CHECK(!folders.has_value());
  if (!folders) {
    CHECK(folders.error() == ENOENT);
  }
}

void TestAFolderThatIsNotAFolderIsTheErrno(const ScratchTree &tree) {
  MakeTree(tree, true, false);
  tree.File("devs/input");
  const auto folders = Open(tree);
  CHECK(!folders.has_value());
  if (!folders) {
    CHECK(folders.error() == ENOTDIR);
  }
}

void TestAFolderKeptSinceTheStartGivesNoFolder(const ScratchTree &tree) {
  MakeTree(tree);
  const auto folders = Open(tree);
  CHECK(folders.has_value());
  if (folders) {
    CHECK(!FolderMadeLater(*folders, "/devs/dri/card0").has_value());
    CHECK(!FolderMadeLater(*folders, "/devs/input/event3").has_value());
    CHECK(!FolderMadeLater(*folders, "/devs/input/by-path/x").has_value());
  }
}

void TestAFolderMissingAtTheStartGivesItsPath(const ScratchTree &tree) {
  MakeTree(tree, true, false);
  const auto folders = Open(tree);
  CHECK(folders.has_value());
  if (folders) {
    // It is there now: made after the start.
    tree.Dir("devs/input");
    ExpectOnlyInputMadeLater(*folders);
  }
}

void TestAFolderRemovedSinceTheStartGivesItsPath(const ScratchTree &tree) {
  MakeTree(tree);
  const auto folders = Open(tree);
  CHECK(folders.has_value());
  if (folders) {
    Remove(tree, "devs/input");
    ExpectOnlyInputMadeLater(*folders);
  }
}

void TestAFolderRemovedAndMadeAgainGivesItsPath(const ScratchTree &tree) {
  MakeTree(tree);
  const auto folders = Open(tree);
  CHECK(folders.has_value());
  if (folders) {
    Remove(tree, "devs/dri");
    tree.Dir("devs/dri");
    CHECK(FolderMadeLater(*folders, "/devs/dri/card0") ==
          std::optional<std::string>("/devs/dri"));
  }
}

void TestANodeOutsideBothFoldersGivesNoFolder(const ScratchTree &tree) {
  MakeTree(tree, false, false);
  const auto folders = Open(tree);
  CHECK(folders.has_value());
  if (folders) {
    CHECK(!FolderMadeLater(*folders, "/devs/other/x").has_value());
    CHECK(!FolderMadeLater(*folders, "/devs/input").has_value());
    CHECK(!FolderMadeLater(*folders, "/devs/inputs/event3").has_value());
    CHECK(!FolderMadeLater(*folders, "").has_value());
  }
}

}  // namespace

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestEveryFolderThatIsThereIsKeptOpen, TestAMissingDeviceFolderIsLeftOut,
       TestAMissingSeatFolderIsTheErrno, TestAFolderThatIsNotAFolderIsTheErrno,
       TestAFolderKeptSinceTheStartGivesNoFolder,
       TestAFolderMissingAtTheStartGivesItsPath,
       TestAFolderRemovedSinceTheStartGivesItsPath,
       TestAFolderRemovedAndMadeAgainGivesItsPath,
       TestANodeOutsideBothFoldersGivesNoFolder});
  return check_status();
}
