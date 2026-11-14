// Covers: display-core R4, R7, R8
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

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

#include "../../../support/check.h"
#include "../../scratch_tree.h"
#include "core/connection.h"
#include "core/policy.h"
#include "shared/devices.h"
#include "shared/unique_fd.h"

namespace {

using solibre::display::DeviceFacts;
using solibre::display::DeviceHandle;
using solibre::display::DeviceKind;
using solibre::display::DeviceTable;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::UniqueFd;

constexpr const char *kNull = "/dev/null";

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
  DeviceTable table(root.Get(), "sys", "/dev");
  const auto fd = table.Open(1, NullFacts(), DeviceKind::kInput, O_RDWR);
  CHECK(fd.has_value());
  if (fd) {
    CHECK((::fcntl(*fd, F_GETFL) & O_ACCMODE) == O_RDWR);
    CHECK((::fcntl(*fd, F_GETFD) & FD_CLOEXEC) != 0);
  }
}

void TestOpenKeepsTheReadOnlyAccessItWasGiven() {
  const UniqueFd root = OpenRoot();
  DeviceTable table(root.Get(), "sys", "/dev");
  const auto fd = table.Open(1, NullFacts(), DeviceKind::kInput, O_RDONLY);
  CHECK(fd.has_value());
  if (fd) {
    CHECK((::fcntl(*fd, F_GETFL) & O_ACCMODE) == O_RDONLY);
  }
}

void TestOpenRefusesADeviceThatIsNotTheOneDescribed() {
  const UniqueFd root = OpenRoot();
  DeviceTable table(root.Get(), "sys", "/dev");
  DeviceFacts facts = NullFacts();
  facts.rdev += 1;
  const std::size_t before = OpenDescriptors();
  const auto fd = table.Open(1, facts, DeviceKind::kInput, O_RDWR);
  CHECK(!fd.has_value());
  if (!fd) {
    CHECK(fd.error() == ENODEV);
  }
  CHECK(OpenDescriptors() == before);
}

void TestOpenDoesNotFollowALink(const ScratchTree &tree) {
  tree.Link("devs/alias", kNull);
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const UniqueFd root(::open(tree.Root().c_str(), O_RDONLY | O_DIRECTORY));
  DeviceTable table(root.Get(), "sys", "/devs");
  const auto fd =
      table.Open(1, NullFacts("/devs/alias"), DeviceKind::kInput, O_RDWR);
  CHECK(!fd.has_value());
  if (!fd) {
    CHECK(fd.error() == ELOOP);
  }
}

void TestOpenGivesTheErrnoOfAMissingDevice() {
  const UniqueFd root = OpenRoot();
  DeviceTable table(root.Get(), "sys", "/dev");
  const auto fd =
      table.Open(1, NullFacts("/dev/none-such"), DeviceKind::kInput, O_RDWR);
  CHECK(!fd.has_value());
  if (!fd) {
    CHECK(fd.error() == ENOENT);
  }
}

void ExpectOpenFails(DeviceTable &table, const std::string &path, int error) {
  const std::size_t before = OpenDescriptors();
  const auto fd = table.Open(1, NullFacts(path), DeviceKind::kInput, O_RDWR);
  CHECK(!fd.has_value());
  if (!fd) {
    CHECK(fd.error() == error);
  }
  CHECK(OpenDescriptors() == before);
}

// The kernel keeps the open inside the devices folder, whatever the path
// says: `..` leaving it, and a link on the way, are refused.
void TestOpenStaysBeneathTheDevicesFolder() {
  const UniqueFd root = OpenRoot();
  DeviceTable table(root.Get(), "sys", "/dev");
  ExpectOpenFails(table, "/dev/../dev/null", EXDEV);
  ExpectOpenFails(table, "/dev/../etc/passwd", EXDEV);
}

void TestOpenRefusesALinkOnTheWay(const ScratchTree &tree) {
  tree.Dir("devs/real");
  tree.Link("devs/sub", "real");
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const UniqueFd root(::open(tree.Root().c_str(), O_RDONLY | O_DIRECTORY));
  DeviceTable table(root.Get(), "sys", "/devs");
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
  DeviceTable table(root.Get(), "sys", "/dev");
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
  DeviceTable table(root.Get(), "sys", "/dev");
  CHECK(!table.TakeBack(7).has_value());
}

void TestDestroyingTheTableClosesWhatItStillHolds() {
  const UniqueFd root = OpenRoot();
  const std::size_t before = OpenDescriptors();
  {
    DeviceTable table(root.Get(), "sys", "/dev");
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
  DeviceTable table(root.Get(), "sys", "/dev");
  const auto link = table.ReadLink("/a/link");
  CHECK(link.has_value());
  const auto facts = table.Describe("/a/plain");
  CHECK(facts.has_value());
  if (facts) {
    CHECK(!facts->character_device);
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
                TestTheTableReadsLinksAndFactsBeneathItsRoot});
  return check_status();
}
