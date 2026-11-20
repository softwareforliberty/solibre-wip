// Covers: display-core R2; scene-workers R14
//
// The runtime folder made beneath a root descriptor, with the test's own ids:
// created, repaired, refused when a link or a file is in the way, and the
// socket's path cleared. Over scratch trees.
#include "sys/runtime_folder.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "../../../support/check.h"
#include "../../expect.h"
#include "../../scratch_tree.h"
#include "shared/runtime_layout.h"
#include "shared/unique_fd.h"

// The values below are the spec's own: the table's modes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::DisplayIds;
using solibre::display::LayoutEntry;
using solibre::display::LayoutIds;
using solibre::display::MakeRuntimeFolder;
using solibre::display::RuntimeFolderError;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::SeatHelperLayout;
using solibre::display::UniqueFd;
using solibre::display::testing::Expect;

constexpr const char *kRootPath = "run";
constexpr const char *kRuntime = "org.solibre.display";
constexpr const char *kSeat = "org.solibre.display/seat";
constexpr const char *kSocket = "org.solibre.display/seat/socket";
constexpr const char *kCore = "org.solibre.display/core";
constexpr const char *kApps = "org.solibre.display/apps";
constexpr const char *kWorkers = "org.solibre.display/workers";

// The spec's table, every owner this process's own, as a test may chown only
// to itself.
std::vector<LayoutEntry> OwnLayout() {
  std::vector<LayoutEntry> layout = SeatHelperLayout(LayoutIds{
      DisplayIds{::getuid(), ::getgid()}, DisplayIds{::getuid(), ::getgid()},
      DisplayIds{::getuid(), ::getgid()}});
  for (LayoutEntry &entry : layout) {
    entry.uid = ::getuid();
    entry.gid = ::getgid();
  }
  return layout;
}

UniqueFd OpenRoot(const ScratchTree &tree) {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open(tree.Root().c_str(), O_RDONLY | O_DIRECTORY));
}

UniqueFd OpenPlain(const ScratchTree &tree, const std::string &relative) {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open((tree.Root() + "/" + relative).c_str(), O_RDONLY));
}

std::optional<RuntimeFolderError> Make(const ScratchTree &tree) {
  const UniqueFd root = OpenRoot(tree);
  return MakeRuntimeFolder(root.Get(), kRootPath, OwnLayout());
}

std::optional<struct stat> Stat(const ScratchTree &tree,
                                const std::string &relative) {
  struct stat info {};
  if (::lstat((tree.Root() + "/" + relative).c_str(), &info) != 0) {
    return std::nullopt;
  }
  return info;
}

void ExpectFolder(const ScratchTree &tree, const std::string &relative,
                  unsigned mode) {
  const auto info = Stat(tree, relative);
  CHECK(info.has_value());
  if (info) {
    CHECK(S_ISDIR(info->st_mode));
    CHECK((info->st_mode & 07777U) == mode);
    CHECK(info->st_uid == ::getuid());
    CHECK(info->st_gid == ::getgid());
  }
}

void ExpectError(const std::optional<RuntimeFolderError> &error,
                 RuntimeFolderError::Kind kind, const std::string &path) {
  CHECK(error.has_value());
  if (error) {
    CHECK(error->kind == kind);
    CHECK(error->path == path);
  }
}

void TestEveryFolderOfTheTableIsMadeWithItsModeAndOwner(
    const ScratchTree &tree) {
  CHECK(!Make(tree).has_value());
  ExpectFolder(tree, kRuntime, 0755);
  ExpectFolder(tree, kSeat, 0750);
  ExpectFolder(tree, kCore, 0755);
  ExpectFolder(tree, kApps, 02750);
  ExpectFolder(tree, kWorkers, 02770);
}

void TestNothingElseIsMade(const ScratchTree &tree) {
  CHECK(!Make(tree).has_value());
  CHECK(!Stat(tree, kSocket).has_value());
  CHECK(!Stat(tree, "org.solibre.display/core/frame-times").has_value());
  CHECK(!Stat(tree, "org.solibre.display/apps/socket").has_value());
}

void TestAFolderThatExistsHasItsModeSet(const ScratchTree &tree) {
  tree.Dir(kSeat);
  tree.Dir(kCore);
  tree.SetMode(kSeat, std::filesystem::perms::all);
  tree.SetMode(kCore, std::filesystem::perms::owner_all);
  CHECK(!Make(tree).has_value());
  ExpectFolder(tree, kSeat, 0750);
  ExpectFolder(tree, kCore, 0755);
}

// An existing folder with another group has its group set, where the test may
// give it one; the others, which are this process's own, show nothing.
void TestEveryEntryInTheWorkersFolderIsRemoved(const ScratchTree &tree) {
  tree.File("org.solibre.display/workers/123");
  tree.File("org.solibre.display/workers/.hidden");
  tree.Fifo("org.solibre.display/workers/fifo");
  tree.File("org.solibre.display/workers/sub/deeper/file");
  tree.File("org.solibre.display/workers/sub/.dot");
  tree.File("precious");
  tree.Link("org.solibre.display/workers/link", "../../precious");
  CHECK(!Make(tree).has_value());
  ExpectFolder(tree, kWorkers, 02770);
  CHECK(std::filesystem::is_empty(tree.Root() + "/" + kWorkers));
  CHECK(Stat(tree, "precious").has_value());
}

void TestAFolderLinkInTheWorkersFolderIsRemovedAndNotFollowed(
    const ScratchTree &tree) {
  tree.File("elsewhere/kept");
  tree.Link("org.solibre.display/workers/folder", "../../elsewhere");
  CHECK(!Make(tree).has_value());
  CHECK(std::filesystem::is_empty(tree.Root() + "/" + kWorkers));
  CHECK(Stat(tree, "elsewhere/kept").has_value());
}

void TestNoOtherFolderIsEmptied(const ScratchTree &tree) {
  tree.File("org.solibre.display/apps/leftover");
  tree.File("org.solibre.display/seat/leftover");
  tree.File("org.solibre.display/core/leftover");
  CHECK(!Make(tree).has_value());
  CHECK(Stat(tree, "org.solibre.display/apps/leftover").has_value());
  CHECK(Stat(tree, "org.solibre.display/seat/leftover").has_value());
  CHECK(Stat(tree, "org.solibre.display/core/leftover").has_value());
}

void TestAnEmptyingFailureNamesThePathAndTheErrno(const ScratchTree &tree) {
  // A folder cannot be emptied beneath one that cannot be searched.
  tree.File("org.solibre.display/workers/sub/file");
  tree.SetMode("org.solibre.display/workers/sub", std::filesystem::perms::none);
  const auto error = Make(tree);
  tree.SetMode("org.solibre.display/workers/sub",
               std::filesystem::perms::owner_all);
  if (::getuid() == 0) {
    std::puts("skipped: root may search any folder");
    return;
  }
  ExpectError(error, RuntimeFolderError::Kind::kCannotCreate,
              "run/org.solibre.display/workers");
  if (error) {
    CHECK(error->error == EACCES);
  }
}

void TestATreeTooDeepToBeAWorkersIsRefused(const ScratchTree &tree) {
  std::string deep = std::string(kWorkers);
  for (int level = 0; level < 20; ++level) {
    deep += "/d";
  }
  tree.Dir(deep);
  const auto error = Make(tree);
  ExpectError(error, RuntimeFolderError::Kind::kCannotCreate,
              "run/org.solibre.display/workers");
  if (error) {
    CHECK(error->error == ELOOP);
  }
}

void TestAFolderThatExistsHasItsOwnerSet(const ScratchTree &tree) {
  tree.Dir(kSeat);
  const UniqueFd seat(tree.OpenFolder(kSeat));
  const gid_t other = ::getgid() + 1;
  if (::fchown(seat.Get(), ::getuid(), other) != 0) {
    std::puts("skipped: this process may not give a folder another group");
    return;
  }
  CHECK(!Make(tree).has_value());
  const auto info = Stat(tree, kSeat);
  CHECK(info.has_value());
  if (info) {
    CHECK(info->st_gid == ::getgid());
  }
}

void TestAnExistingTreeIsKeptAndTheCallCanBeRepeated(const ScratchTree &tree) {
  tree.File("org.solibre.display/core/frame-times");
  CHECK(!Make(tree).has_value());
  CHECK(!Make(tree).has_value());
  CHECK(Stat(tree, "org.solibre.display/core/frame-times").has_value());
}

void TestALinkAtTheRuntimeFolderIsRefusedAndNotFollowed(
    const ScratchTree &tree) {
  tree.Dir("elsewhere");
  tree.SetMode("elsewhere", std::filesystem::perms::owner_all |
                                std::filesystem::perms::group_exec |
                                std::filesystem::perms::others_exec);
  tree.Link(kRuntime, "elsewhere");
  ExpectError(Make(tree), RuntimeFolderError::Kind::kNotAFolder,
              "run/org.solibre.display");
  const auto info = Stat(tree, "elsewhere");
  CHECK(info.has_value());
  if (info) {
    CHECK((info->st_mode & 07777U) == 0711);
  }
  CHECK(!Stat(tree, "elsewhere/seat").has_value());
}

void TestAFileAtAFolderIsRefused(const ScratchTree &tree) {
  tree.Dir(kRuntime);
  tree.File(kSeat);
  ExpectError(Make(tree), RuntimeFolderError::Kind::kNotAFolder,
              "run/org.solibre.display/seat");
}

void TestALinkAtANestedFolderIsRefused(const ScratchTree &tree) {
  tree.Dir("elsewhere");
  tree.Link(kCore, "../../elsewhere");
  ExpectError(Make(tree), RuntimeFolderError::Kind::kNotAFolder,
              "run/org.solibre.display/core");
  CHECK(Stat(tree, kSeat).has_value());
  CHECK(!Stat(tree, "elsewhere/x").has_value());
}

void TestAFileAtTheSocketIsReplaced(const ScratchTree &tree) {
  tree.File(kSocket);
  CHECK(!Make(tree).has_value());
  CHECK(!Stat(tree, kSocket).has_value());
}

void TestALinkAtTheSocketIsRemovedAndItsTargetKept(const ScratchTree &tree) {
  tree.File("precious");
  tree.Link(kSocket, "../../precious");
  CHECK(!Make(tree).has_value());
  CHECK(!Stat(tree, kSocket).has_value());
  CHECK(Stat(tree, "precious").has_value());
}

void TestAnythingElseAtTheSocketIsReplaced(const ScratchTree &tree) {
  tree.Fifo(kSocket);
  CHECK(!Make(tree).has_value());
  CHECK(!Stat(tree, kSocket).has_value());
}

void TestAFolderAtTheSocketIsRefused(const ScratchTree &tree) {
  tree.Dir(kSocket);
  ExpectError(Make(tree), RuntimeFolderError::Kind::kIsAFolder,
              "run/org.solibre.display/seat/socket");
  CHECK(Stat(tree, kSocket).has_value());
}

void TestAnyOtherFailureNamesThePathAndTheErrno(const ScratchTree &tree) {
  tree.File("plain");
  const UniqueFd not_a_file = OpenPlain(tree, "plain");
  const auto error =
      MakeRuntimeFolder(not_a_file.Get(), kRootPath, OwnLayout());
  ExpectError(error, RuntimeFolderError::Kind::kCannotCreate,
              "run/org.solibre.display");
  if (error) {
    CHECK(error->error == ENOTDIR);
  }
}

void TestTheMessagesAreTheSpecsWords([[maybe_unused]] const ScratchTree &tree) {
  RuntimeFolderError error;
  error.path = "run/x";
  error.kind = RuntimeFolderError::Kind::kNotAFolder;
  CHECK(error.Message() == "seat-helper: run/x is not a folder");
  error.kind = RuntimeFolderError::Kind::kIsAFolder;
  CHECK(error.Message() == "seat-helper: run/x is a folder");
  error.kind = RuntimeFolderError::Kind::kCannotCreate;
  error.error = ENOTDIR;
  CHECK(error.Message() == "seat-helper: cannot create run/x: Not a directory");
}

// The seat helper's rows are the device helper's with three differences.
void TestTheSeatHelpersRowsDifferFromTheDeviceHelpersInThree(
    [[maybe_unused]] const ScratchTree &tree) {
  const LayoutIds ids{DisplayIds{1, 2}, DisplayIds{3, 4}, DisplayIds{5, 6}};
  const std::vector<LayoutEntry> seat = SeatHelperLayout(ids);
  const std::vector<LayoutEntry> device = solibre::display::RuntimeLayout(ids);
  Expect(seat.size() == 7);
  Expect(device.size() == 7);
  if (seat.size() != 7 || device.size() != 7) {
    return;
  }
  for (std::size_t row = 0; row < 7; ++row) {
    Expect(seat[row].uid == device[row].uid);
    Expect(seat[row].gid == device[row].gid);
    Expect(seat[row].kind == device[row].kind);
    Expect(seat[row].emptied == (row == 6));
    Expect(seat[row].path ==
           (row == 2 ? solibre::display::kSocketPath : device[row].path));
    Expect(seat[row].mode == (row == 1 ? 0750U : device[row].mode));
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestEveryFolderOfTheTableIsMadeWithItsModeAndOwner,
                TestNothingElseIsMade,
                TestAFolderThatExistsHasItsModeSet,
                TestEveryEntryInTheWorkersFolderIsRemoved,
                TestAFolderLinkInTheWorkersFolderIsRemovedAndNotFollowed,
                TestNoOtherFolderIsEmptied,
                TestAnEmptyingFailureNamesThePathAndTheErrno,
                TestATreeTooDeepToBeAWorkersIsRefused,
                TestAFolderThatExistsHasItsOwnerSet,
                TestAnExistingTreeIsKeptAndTheCallCanBeRepeated,
                TestALinkAtTheRuntimeFolderIsRefusedAndNotFollowed,
                TestAFileAtAFolderIsRefused,
                TestALinkAtANestedFolderIsRefused,
                TestAFileAtTheSocketIsReplaced,
                TestALinkAtTheSocketIsRemovedAndItsTargetKept,
                TestAnythingElseAtTheSocketIsReplaced,
                TestAFolderAtTheSocketIsRefused,
                TestAnyOtherFailureNamesThePathAndTheErrno,
                TestTheMessagesAreTheSpecsWords,
                TestTheSeatHelpersRowsDifferFromTheDeviceHelpersInThree});
  return check_status();
}
