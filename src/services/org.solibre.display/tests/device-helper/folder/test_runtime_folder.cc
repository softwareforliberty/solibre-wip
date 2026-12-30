// Covers: seat-helper-split R2, R30
//
// The runtime folder made beneath a root descriptor with the table's own
// owners, as uid 0 holding only `CAP_CHOWN` (the audit's container; the gate's
// run, with every capability, passes too): each folder new, each folder there
// and right left alone, its ctime too, each folder there with another owner,
// group and mode repaired, a link or a file in the way refused, and the device
// socket `root:<group>` 0660 once it is bound. Over scratch trees.
#include "sys/runtime_folder.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "helper-common/sys/socket.h"
#include "kit/unique_fd.h"
#include "shared/runtime_layout.h"

// The values below are the spec's own: the table's modes and ids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::BindHelperSocket;
using solibre::display::DisplayIds;
using solibre::display::LayoutIds;
using solibre::display::MakeRuntimeFolder;
using solibre::display::RuntimeFolderError;
using solibre::display::RuntimeLayout;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

constexpr const char *kRootPath = "run";
constexpr const char *kRuntime = "org.solibre.display";
constexpr const char *kSeat = "org.solibre.display/seat";
constexpr const char *kDevices = "org.solibre.display/seat/devices";
constexpr const char *kCore = "org.solibre.display/core";
constexpr const char *kApps = "org.solibre.display/apps";
constexpr const char *kWorkers = "org.solibre.display/workers";

constexpr uid_t kDisplayUid = 1234;
constexpr gid_t kDisplayGid = 2345;
constexpr uid_t kWorkerUid = 3456;
constexpr gid_t kWorkerGid = 4567;
constexpr uid_t kAppUid = 5678;
constexpr gid_t kAppGid = 6789;

// The table with ids that are none of the test's own.
std::vector<solibre::display::LayoutEntry> Layout() {
  return RuntimeLayout(
      LayoutIds{.display = DisplayIds{.uid = kDisplayUid, .gid = kDisplayGid},
                .worker = DisplayIds{.uid = kWorkerUid, .gid = kWorkerGid},
                .app = DisplayIds{.uid = kAppUid, .gid = kAppGid}});
}

UniqueFd OpenRoot(const ScratchTree &tree) {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open(tree.Root().c_str(), O_RDONLY | O_DIRECTORY));
}

std::optional<RuntimeFolderError> Make(const ScratchTree &tree) {
  const UniqueFd root = OpenRoot(tree);
  return MakeRuntimeFolder(root.Get(), kRootPath, Layout());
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
                  uid_t uid, gid_t gid, unsigned mode) {
  const auto info = Stat(tree, relative);
  Expect(info.has_value());
  if (info) {
    Expect(S_ISDIR(info->st_mode));
    Expect((info->st_mode & 07777U) == mode);
    Expect(info->st_uid == uid);
    Expect(info->st_gid == gid);
  }
}

// The table's folders, each with the owner, group and mode it gives.
void ExpectTheTable(const ScratchTree &tree) {
  ExpectFolder(tree, kRuntime, 0, 0, 0755);
  ExpectFolder(tree, kSeat, 0, kDisplayGid, 02750);
  ExpectFolder(tree, kCore, kDisplayUid, kDisplayGid, 0755);
  ExpectFolder(tree, kApps, kDisplayUid, kAppGid, 02750);
  ExpectFolder(tree, kWorkers, kWorkerUid, kDisplayGid, 02770);
}

void ExpectError(const std::optional<RuntimeFolderError> &error,
                 RuntimeFolderError::Kind kind, const std::string &path) {
  Expect(error.has_value());
  if (error) {
    Expect(error->kind == kind);
    Expect(error->path == path);
  }
}

// A `stat` of nothing, for a folder that is missing.
struct stat Blank() { return {}; }

// Gives a folder another owner, group and mode. The mode first, while the
// folder is root's: with only `CAP_CHOWN`, root may not change another owner's.
void Alter(const ScratchTree &tree, const std::string &relative, uid_t uid,
           gid_t gid, mode_t mode) {
  const std::string path = tree.Root() + "/" + relative;
  Expect(::fchmodat(AT_FDCWD, path.c_str(), mode, 0) == 0);
  Expect(::fchownat(AT_FDCWD, path.c_str(), uid, gid, 0) == 0);
}

// Gives the table's folders back to root, a parent before its children, so
// that the tree can be removed by a root that holds only `CAP_CHOWN`.
class Tidy {
 public:
  explicit Tidy(const ScratchTree &tree) : tree_(tree) {}
  ~Tidy() { Release(); }
  Tidy(const Tidy &) = delete;
  Tidy &operator=(const Tidy &) = delete;
  Tidy(Tidy &&) = delete;
  Tidy &operator=(Tidy &&) = delete;

  /// Gives the folders back now, so that a test may look inside them.
  void Release() const {
    for (const char *folder : {kRuntime, kSeat, kCore, kApps, kWorkers}) {
      const std::string path = tree_.Root() + "/" + folder;
      static_cast<void>(::fchownat(AT_FDCWD, path.c_str(), 0, 0, 0));
      static_cast<void>(::fchmodat(AT_FDCWD, path.c_str(), 0777, 0));
    }
  }

 private:
  const ScratchTree &tree_;
};

bool Skipped() {
  if (::geteuid() == 0) {
    return false;
  }
  std::puts("skipped: the folder's owners are made by uid 0");
  return true;
}

void TestEveryFolderIsNewWithItsOwnerGroupAndMode(const ScratchTree &tree) {
  if (Skipped()) {
    return;
  }
  const Tidy tidy(tree);
  Expect(!Make(tree).has_value());
  ExpectTheTable(tree);
  // Only folders: the sockets and the core's files are made by others.
  tidy.Release();
  Expect(!Stat(tree, kDevices).has_value());
  Expect(!Stat(tree, "org.solibre.display/core/frame-times").has_value());
  Expect(!Stat(tree, "org.solibre.display/apps/socket").has_value());
}

void TestEveryFolderThereAndRightIsLeftAloneItsCtimeToo(
    const ScratchTree &tree) {
  if (Skipped()) {
    return;
  }
  const Tidy tidy(tree);
  Expect(!Make(tree).has_value());
  const std::vector<std::string> folders{kRuntime, kSeat, kCore, kApps,
                                         kWorkers};
  std::vector<struct stat> before;
  before.reserve(folders.size());
  for (const std::string &folder : folders) {
    before.push_back(Stat(tree, folder).value_or(Blank()));
  }
  // The kernel stamps a change with the time of its clock tick, so the second
  // call must come later than one tick for a change to show.
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  Expect(!Make(tree).has_value());
  for (std::size_t index = 0; index < folders.size(); ++index) {
    const auto after = Stat(tree, folders[index]);
    Expect(after.has_value());
    if (after) {
      Expect(after->st_ctim.tv_sec == before[index].st_ctim.tv_sec);
      Expect(after->st_ctim.tv_nsec == before[index].st_ctim.tv_nsec);
      Expect(after->st_mtim.tv_nsec == before[index].st_mtim.tv_nsec);
      Expect(after->st_ino == before[index].st_ino);
    }
  }
  ExpectTheTable(tree);
}

void TestEveryFolderThereWithAnotherOwnerGroupAndModeIsRepaired(
    const ScratchTree &tree) {
  if (Skipped()) {
    return;
  }
  const Tidy tidy(tree);
  for (const char *folder : {kRuntime, kSeat, kCore, kApps, kWorkers}) {
    tree.Dir(folder);
  }
  // Each with an owner, group and mode that is none of its own.
  Alter(tree, kRuntime, 4000, 4001, 0777);
  Alter(tree, kSeat, 4002, 4003, 0700);
  Alter(tree, kCore, 0, 0, 02777);
  Alter(tree, kApps, kAppUid, kDisplayGid, 0755);
  Alter(tree, kWorkers, kDisplayUid, kAppGid, 0750);
  Expect(!Make(tree).has_value());
  ExpectTheTable(tree);
}

void TestAFolderWithOnlyItsModeWrongHasItsModeSet(const ScratchTree &tree) {
  if (Skipped()) {
    return;
  }
  const Tidy tidy(tree);
  tree.Dir(kSeat);
  Alter(tree, kRuntime, 0, 0, 0755);
  Alter(tree, kSeat, 0, kDisplayGid, 0750);
  Expect(!Make(tree).has_value());
  // The set-group-id bit is the table's, which the old mode lacked.
  ExpectFolder(tree, kSeat, 0, kDisplayGid, 02750);
}

void TestAnExistingTreeIsKeptAndTheCallCanBeRepeated(const ScratchTree &tree) {
  if (Skipped()) {
    return;
  }
  const Tidy tidy(tree);
  tree.File("org.solibre.display/core/frame-times");
  Expect(!Make(tree).has_value());
  Expect(!Make(tree).has_value());
  ExpectTheTable(tree);
  tidy.Release();
  Expect(Stat(tree, "org.solibre.display/core/frame-times").has_value());
}

void TestALinkAtTheRuntimeFolderIsRefusedAndNotFollowed(
    const ScratchTree &tree) {
  if (Skipped()) {
    return;
  }
  const Tidy tidy(tree);
  tree.Dir("elsewhere");
  tree.SetMode("elsewhere", std::filesystem::perms::owner_all |
                                std::filesystem::perms::group_exec |
                                std::filesystem::perms::others_exec);
  tree.Link(kRuntime, "elsewhere");
  ExpectError(Make(tree), RuntimeFolderError::Kind::kNotAFolder,
              "run/org.solibre.display");
  const auto info = Stat(tree, "elsewhere");
  Expect(info.has_value());
  if (info) {
    Expect((info->st_mode & 07777U) == 0711);
  }
  Expect(!Stat(tree, "elsewhere/seat").has_value());
}

void TestAFileOrALinkAtANestedFolderIsRefused(const ScratchTree &tree) {
  if (Skipped()) {
    return;
  }
  const Tidy tidy(tree);
  tree.Dir(kRuntime);
  tree.File(kSeat);
  ExpectError(Make(tree), RuntimeFolderError::Kind::kNotAFolder,
              "run/org.solibre.display/seat");
  Expect(std::filesystem::remove(tree.Root() + "/" + kSeat));
  tree.Dir("elsewhere");
  tree.Link(kCore, "../../elsewhere");
  ExpectError(Make(tree), RuntimeFolderError::Kind::kNotAFolder,
              "run/org.solibre.display/core");
  Expect(!Stat(tree, "elsewhere/x").has_value());
}

void TestNothingInsideTheCoreTheAppsOrTheWorkersIsChanged(
    const ScratchTree &tree) {
  if (Skipped()) {
    return;
  }
  const Tidy tidy(tree);
  tree.File("org.solibre.display/workers/123");
  tree.File("org.solibre.display/apps/socket");
  tree.File("org.solibre.display/core/windows");
  // The process helper's socket path (R2): the device helper changes nothing
  // there.
  tree.File("org.solibre.display/seat/processes");
  const auto before = Stat(tree, "org.solibre.display/seat/processes");
  Expect(before.has_value());
  Expect(!Make(tree).has_value());
  // Root, holding only `CAP_CHOWN`, may not search folders of others'.
  tidy.Release();
  const auto after = Stat(tree, "org.solibre.display/seat/processes");
  Expect(after.has_value());
  if (before && after) {
    Expect(after->st_ino == before->st_ino);
    Expect(after->st_mode == before->st_mode);
    Expect(after->st_uid == before->st_uid);
  }
  Expect(Stat(tree, "org.solibre.display/workers/123").has_value());
  Expect(Stat(tree, "org.solibre.display/apps/socket").has_value());
  Expect(Stat(tree, "org.solibre.display/core/windows").has_value());
}

void TestTheDeviceSocketIsRootsWithTheDisplayGroupAnd0660AfterABind(
    const ScratchTree &tree) {
  if (Skipped()) {
    return;
  }
  const Tidy tidy(tree);
  Expect(!Make(tree).has_value());
  const auto bound = BindHelperSocket(tree.Root() + "/" + kDevices);
  Expect(bound.has_value());
  const auto info = Stat(tree, kDevices);
  Expect(info.has_value());
  if (info) {
    Expect(S_ISSOCK(info->st_mode));
    Expect((info->st_mode & 07777U) == 0660);
    Expect(info->st_uid == 0);
    Expect(info->st_gid == kDisplayGid);
  }
}

void TestAnyOtherFailureNamesThePathAndTheErrno(const ScratchTree &tree) {
  tree.File("plain");
  const std::string plain = tree.Root() + "/plain";
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const UniqueFd not_a_folder(::open(plain.c_str(), O_RDONLY));
  const auto error = MakeRuntimeFolder(not_a_folder.Get(), kRootPath, Layout());
  ExpectError(error, RuntimeFolderError::Kind::kCannotCreate,
              "run/org.solibre.display");
  if (error) {
    Expect(error->error == ENOTDIR);
  }
}

void TestTheMessagesAreTheSpecsWords([[maybe_unused]] const ScratchTree &tree) {
  RuntimeFolderError error;
  error.path = "run/x";
  error.kind = RuntimeFolderError::Kind::kNotAFolder;
  Expect(error.Message() == "device-helper: run/x is not a folder");
  error.kind = RuntimeFolderError::Kind::kCannotCreate;
  error.error = ENOTDIR;
  Expect(error.Message() ==
         "device-helper: cannot create run/x: Not a directory");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestEveryFolderIsNewWithItsOwnerGroupAndMode,
                TestEveryFolderThereAndRightIsLeftAloneItsCtimeToo,
                TestEveryFolderThereWithAnotherOwnerGroupAndModeIsRepaired,
                TestAFolderWithOnlyItsModeWrongHasItsModeSet,
                TestAnExistingTreeIsKeptAndTheCallCanBeRepeated,
                TestALinkAtTheRuntimeFolderIsRefusedAndNotFollowed,
                TestAFileOrALinkAtANestedFolderIsRefused,
                TestNothingInsideTheCoreTheAppsOrTheWorkersIsChanged,
                TestTheDeviceSocketIsRootsWithTheDisplayGroupAnd0660AfterABind,
                TestAnyOtherFailureNamesThePathAndTheErrno,
                TestTheMessagesAreTheSpecsWords});
  return check_status();
}
