// Covers: display-core R4, R7, R8; seat-helper-split R3, R4, R5, R35
//
// The table of opened devices over /dev/null, a character device every test
// host has: opened without following links and checked against the facts, and
// taken back with its result checked. Neither take-back ioctl means anything
// to /dev/null, so each reports its failure.
#include "sys/device_ops.h"

#include <drm/drm.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "core/connection.h"
#include "core/policy.h"
#include "kit/unique_fd.h"
#include "shared/devices.h"
#include "shared/runtime_layout.h"
#include "sys/sandbox_folders.h"

namespace {

using solibre::display::DeviceFacts;
using solibre::display::DeviceHandle;
using solibre::display::DeviceKind;
using solibre::display::DeviceTable;
using solibre::display::SandboxFolders;
using solibre::kit::UniqueFd;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

constexpr const char *kNull = "/dev/null";

// No folder was named for a path rule, so none can have been made later.
const SandboxFolders kNoFolders;

// How many descriptors this process holds, to show that none is left behind.
std::size_t OpenDescriptors() {
  std::size_t count = 0;
  std::error_code error;
  for (const auto &entry :
       std::filesystem::directory_iterator("/proc/self/fd", error)) {
    static_cast<void>(entry);
    ++count;
  }
  return count;
}

UniqueFd OpenRoot() {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
}

DeviceFacts NullFacts(const std::string &path = kNull) {
  struct stat info {};
  CHECK(::stat(kNull, &info) == 0);
  DeviceFacts facts;
  facts.path = path;
  facts.character_device = S_ISCHR(info.st_mode);
  facts.rdev = info.st_rdev;
  return facts;
}

void TestOpenGivesADescriptorWithTheFlags() {
  const UniqueFd root = OpenRoot();
  DeviceTable table(root.Get(), "sys", "/dev", kNoFolders);
  const auto fd = table.Open(1, NullFacts(), DeviceKind::kInput, O_RDWR);
  CHECK(fd.has_value());
  if (fd) {
    CHECK((::fcntl(*fd, F_GETFL) & O_ACCMODE) == O_RDWR);
    CHECK((::fcntl(*fd, F_GETFD) & FD_CLOEXEC) != 0);
  }
}

void TestOpenKeepsTheReadOnlyAccessItWasGiven() {
  const UniqueFd root = OpenRoot();
  DeviceTable table(root.Get(), "sys", "/dev", kNoFolders);
  const auto fd = table.Open(1, NullFacts(), DeviceKind::kInput, O_RDONLY);
  CHECK(fd.has_value());
  if (fd) {
    CHECK((::fcntl(*fd, F_GETFL) & O_ACCMODE) == O_RDONLY);
  }
}

void TestOpenRefusesADeviceThatIsNotTheOneDescribed() {
  const UniqueFd root = OpenRoot();
  DeviceTable table(root.Get(), "sys", "/dev", kNoFolders);
  DeviceFacts facts = NullFacts();
  facts.rdev += 1;
  const std::size_t before = OpenDescriptors();
  const auto fd = table.Open(1, facts, DeviceKind::kInput, O_RDWR);
  CHECK(!fd.has_value());
  if (!fd) {
    CHECK(fd.error().error == ENODEV);
  }
  CHECK(OpenDescriptors() == before);
}

void TestOpenDoesNotFollowALink(const ScratchTree &tree) {
  tree.Link("devs/alias", kNull);
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const UniqueFd root(::open(tree.Root().c_str(), O_RDONLY | O_DIRECTORY));
  DeviceTable table(root.Get(), "sys", "/devs", kNoFolders);
  const auto fd =
      table.Open(1, NullFacts("/devs/alias"), DeviceKind::kInput, O_RDWR);
  CHECK(!fd.has_value());
  if (!fd) {
    CHECK(fd.error().error == ELOOP);
  }
}

void TestOpenGivesTheErrnoOfAMissingDevice() {
  const UniqueFd root = OpenRoot();
  DeviceTable table(root.Get(), "sys", "/dev", kNoFolders);
  const auto fd =
      table.Open(1, NullFacts("/dev/none-such"), DeviceKind::kInput, O_RDWR);
  CHECK(!fd.has_value());
  if (!fd) {
    CHECK(fd.error().error == ENOENT);
  }
}

void ExpectOpenFails(DeviceTable &table, const std::string &path, int error) {
  const std::size_t before = OpenDescriptors();
  const auto fd = table.Open(1, NullFacts(path), DeviceKind::kInput, O_RDWR);
  CHECK(!fd.has_value());
  if (!fd) {
    CHECK(fd.error().error == error);
  }
  CHECK(OpenDescriptors() == before);
}

// The kernel keeps the open inside the devices folder, whatever the path
// says: `..` leaving it, and a link on the way, are refused.
void TestOpenStaysBeneathTheDevicesFolder() {
  const UniqueFd root = OpenRoot();
  DeviceTable table(root.Get(), "sys", "/dev", kNoFolders);
  ExpectOpenFails(table, "/dev/../dev/null", EXDEV);
  ExpectOpenFails(table, "/dev/../etc/passwd", EXDEV);
}

void TestOpenRefusesALinkOnTheWay(const ScratchTree &tree) {
  tree.Dir("devs/real");
  tree.Link("devs/sub", "real");
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const UniqueFd root(::open(tree.Root().c_str(), O_RDONLY | O_DIRECTORY));
  DeviceTable table(root.Get(), "sys", "/devs", kNoFolders);
  ExpectOpenFails(table, "/devs/sub/null", ELOOP);
}

void ExpectNotTty(
    const std::optional<solibre::display::TakeBackFailure> &failure) {
  CHECK(failure.has_value());
  if (failure) {
    CHECK(failure->path == kNull);
    CHECK(failure->error == ENOTTY);
  }
}

void ExpectTakeBackFails(DeviceKind kind) {
  const UniqueFd root = OpenRoot();
  DeviceTable table(root.Get(), "sys", "/dev", kNoFolders);
  const std::size_t before = OpenDescriptors();
  CHECK(table.Open(1, NullFacts(), kind, O_RDWR).has_value());
  CHECK(OpenDescriptors() == before + 1);
  ExpectNotTty(table.TakeBack(1));
  CHECK(OpenDescriptors() == before);
  CHECK(!table.TakeBack(1).has_value());
}

// The request each kind of device is taken back with: no other ioctl would do
// what the take-back is for.
void TestEachKindIsTakenBackWithItsOwnRequest() {
  CHECK(solibre::display::TakeBackRequest(DeviceKind::kInput) ==
        static_cast<std::uint32_t>(EVIOCREVOKE));
  CHECK(solibre::display::TakeBackRequest(DeviceKind::kScreen) ==
        static_cast<std::uint32_t>(DRM_IOCTL_DROP_MASTER));
}

void TestAnInputTakeBackChecksTheRevoke() {
  ExpectTakeBackFails(DeviceKind::kInput);
}

void TestAScreenTakeBackChecksTheDropOfMaster() {
  ExpectTakeBackFails(DeviceKind::kScreen);
}

void TestTakingBackAnUnknownHandleDoesNothing() {
  const UniqueFd root = OpenRoot();
  DeviceTable table(root.Get(), "sys", "/dev", kNoFolders);
  CHECK(!table.TakeBack(7).has_value());
}

void TestDestroyingTheTableClosesWhatItStillHolds() {
  const UniqueFd root = OpenRoot();
  const std::size_t before = OpenDescriptors();
  {
    DeviceTable table(root.Get(), "sys", "/dev", kNoFolders);
    CHECK(table.Open(1, NullFacts(), DeviceKind::kInput, O_RDWR).has_value());
    CHECK(table.Open(2, NullFacts(), DeviceKind::kScreen, O_RDWR).has_value());
    CHECK(OpenDescriptors() == before + 2);
  }
  CHECK(OpenDescriptors() == before);
}

void TestTheTableReadsLinksAndFactsBeneathItsRoot(const ScratchTree &tree) {
  tree.Link("a/link", "target");
  tree.File("a/plain");
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const UniqueFd root(::open(tree.Root().c_str(), O_RDONLY | O_DIRECTORY));
  DeviceTable table(root.Get(), "sys", "/dev", kNoFolders);
  const auto link = table.ReadLink("/a/link");
  CHECK(link.has_value());
  const auto facts = table.Describe("/a/plain");
  CHECK(facts.has_value());
  if (facts) {
    CHECK(!facts->character_device);
  }
}

// The refusal of an open that the kernel gives `EACCES`: as root the test
// drops to another user for the call; as any other user the file's own mode
// does it.
constexpr uid_t kOtherUser = 65534;

class OtherUser {
 public:
  OtherUser() : root_(::geteuid() == 0) {
    if (root_) {
      CHECK(::seteuid(kOtherUser) == 0);
    }
  }
  ~OtherUser() {
    if (root_) {
      CHECK(::seteuid(0) == 0);
    }
  }
  OtherUser(const OtherUser &) = delete;
  OtherUser &operator=(const OtherUser &) = delete;
  OtherUser(OtherUser &&) = delete;
  OtherUser &operator=(OtherUser &&) = delete;

 private:
  bool root_;
};

UniqueFd OpenAt(const std::string &path) {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
}

// A tree with `devs/`, `run/<seat>/` and an event file nobody may open.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct ClosedNodeTree {
  explicit ClosedNodeTree(const ScratchTree &tree, bool input_at_start) {
    tree.Dir("devs");
    tree.Dir(std::string("run/") + std::string(solibre::display::kSeatFolder));
    if (input_at_start) {
      tree.Dir("devs/input");
    }
    root = OpenAt(tree.Root());
    machine = OpenAt(tree.Root() + "/run");
    auto opened = solibre::display::OpenSandboxFolders(root.Get(),
                                                       machine.Get(), "/devs");
    CHECK(opened.has_value());
    if (opened) {
      folders = std::move(*opened);
    }
    tree.File("devs/input/event3");
    tree.SetMode("devs/input/event3", std::filesystem::perms::none);
  }
  UniqueFd root;
  UniqueFd machine;
  SandboxFolders folders;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

DeviceFacts EventFacts() {
  DeviceFacts facts;
  facts.path = "/devs/input/event3";
  facts.character_device = true;
  facts.rdev = 1;
  return facts;
}

// The `EACCES` that an open of an event node gives in a tree whose `input/`
// is, or is not, there from the start.
solibre::display::OpenRefused EaccesOpen(const ScratchTree &tree,
                                         bool input_at_start) {
  const ClosedNodeTree closed(tree, input_at_start);
  DeviceTable table(closed.root.Get(), "sys", "/devs", closed.folders);
  const OtherUser other;
  const auto fd = table.Open(1, EventFacts(), DeviceKind::kInput, O_RDWR);
  CHECK(!fd.has_value());
  if (fd) {
    return {};
  }
  CHECK(fd.error().error == EACCES);
  return fd.error();
}

void TestAnEaccesOpenInAFolderMadeAfterTheStartSaysSo(const ScratchTree &tree) {
  CHECK(EaccesOpen(tree, false).made_later ==
        std::optional<std::string>("/devs/input"));
}

void TestAnEaccesOpenInAFolderKeptSinceTheStartSaysNothingOfIt(
    const ScratchTree &tree) {
  CHECK(!EaccesOpen(tree, true).made_later.has_value());
}

void TestAnOpenRefusedForAnotherReasonSaysNothingOfAFolder(
    const ScratchTree &tree) {
  const ClosedNodeTree closed(tree, false);
  DeviceTable table(closed.root.Get(), "sys", "/devs", closed.folders);
  DeviceFacts facts = EventFacts();
  facts.path = "/devs/input/missing";
  const auto fd = table.Open(1, facts, DeviceKind::kInput, O_RDWR);
  CHECK(!fd.has_value());
  if (!fd) {
    CHECK(fd.error().error == ENOENT);
    CHECK(!fd.error().made_later.has_value());
  }
}

}  // namespace

int main(int argc, char **argv) {
  TestOpenGivesADescriptorWithTheFlags();
  TestOpenKeepsTheReadOnlyAccessItWasGiven();
  TestOpenRefusesADeviceThatIsNotTheOneDescribed();
  TestOpenGivesTheErrnoOfAMissingDevice();
  TestOpenStaysBeneathTheDevicesFolder();
  TestEachKindIsTakenBackWithItsOwnRequest();
  TestAnInputTakeBackChecksTheRevoke();
  TestAScreenTakeBackChecksTheDropOfMaster();
  TestTakingBackAnUnknownHandleDoesNothing();
  TestDestroyingTheTableClosesWhatItStillHolds();
  RunTreeCases(argc, argv,
               {TestOpenDoesNotFollowALink, TestOpenRefusesALinkOnTheWay,
                TestTheTableReadsLinksAndFactsBeneathItsRoot,
                TestAnEaccesOpenInAFolderMadeAfterTheStartSaysSo,
                TestAnEaccesOpenInAFolderKeptSinceTheStartSaysNothingOfIt,
                TestAnOpenRefusedForAnotherReasonSaysNothingOfAFolder});
  return check_status();
}
