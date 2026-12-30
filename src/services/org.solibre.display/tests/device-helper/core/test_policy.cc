// Covers: display-core R4; seat-helper-split R3
//
// The `open` table's rows, in order: the flags, the path with its links
// resolved against a fake tree, and which device is allowed.
#include "core/policy.h"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "shared/devices.h"

// The values below are the spec's own: Linux's open flags.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CheckFlags;
using solibre::display::DeviceFacts;
using solibre::display::DeviceKind;
using solibre::display::DeviceLink;
using solibre::display::IsAllowedDevice;
using solibre::display::LinkReader;
using solibre::display::ResolveDevicePath;

constexpr std::string_view kDevices = "/virtual/devices";
constexpr std::uint32_t kNonBlock = 04000;

// A tree of entries and links, for the resolver to read.
class FakeTree {
 public:
  // Adds an entry that is not a link, and every folder above it.
  void Add(const std::string &path) {
    entries_.insert(path);
    for (std::size_t slash = path.find('/', 1); slash != std::string::npos;
         slash = path.find('/', slash + 1)) {
      entries_.insert(path.substr(0, slash));
    }
  }

  void Link(const std::string &path, const std::string &target) {
    Add(path);
    entries_.erase(path);
    links_[path] = target;
  }

  void Fail(const std::string &path, int error) { failures_[path] = error; }

  [[nodiscard]] std::expected<std::optional<std::string>, int> Read(
      std::string_view path) const {
    const std::string key(path);
    if (failures_.contains(key)) {
      return std::unexpected(failures_.at(key));
    }
    if (links_.contains(key)) {
      return links_.at(key);
    }
    if (entries_.contains(key)) {
      return std::nullopt;
    }
    return std::unexpected(ENOENT);
  }

 private:
  std::set<std::string> entries_;
  std::map<std::string, std::string> links_;
  std::map<std::string, int> failures_;
};

// The port over a tree, which records the reads it is given.
class TreeReader : public LinkReader {
 public:
  explicit TreeReader(const FakeTree &tree) : tree_(tree) {}

  [[nodiscard]] std::expected<std::optional<std::string>, int> ReadLink(
      std::string_view path) const override {
    read_.emplace_back(path);
    return tree_.Read(path);
  }

  // Whether every read was of the devices folder, something in it, or a
  // folder above it.
  [[nodiscard]] bool ReadOnlyNearTheFolder() const {
    return std::ranges::all_of(read_, [](const std::string &path) {
      const bool in = path == kDevices || path.starts_with("/virtual/devices/");
      return in || path == "/" || path == "/virtual";
    });
  }

 private:
  const FakeTree &tree_;
  mutable std::vector<std::string> read_;
};

FakeTree Devices() {
  FakeTree tree;
  tree.Add("/virtual/devices/dri/card0");
  tree.Add("/virtual/devices/input/event3");
  tree.Add("/etc/passwd");
  return tree;
}

void ExpectFlags(std::uint32_t flags, std::optional<int> expected) {
  CHECK(CheckFlags(flags) == expected);
}

void ExpectResolved(const FakeTree &tree, std::string_view path,
                    const std::string &expected) {
  const auto resolved = ResolveDevicePath(path, kDevices, TreeReader(tree));
  CHECK(resolved.has_value());
  if (resolved) {
    CHECK(*resolved == expected);
  }
}

void ExpectRefused(const FakeTree &tree, std::string_view path, int error) {
  const auto resolved = ResolveDevicePath(path, kDevices, TreeReader(tree));
  CHECK(!resolved.has_value());
  if (!resolved) {
    CHECK(resolved.error() == error);
  }
}

void TestFlagsAllowEachAccessModeAndNonblock() {
  ExpectFlags(0, std::nullopt);
  ExpectFlags(1, std::nullopt);
  ExpectFlags(2, std::nullopt);
  ExpectFlags(kNonBlock, std::nullopt);
  ExpectFlags(2 | kNonBlock, std::nullopt);
}

void TestFlagsRefuseBothAccessModeBits() {
  ExpectFlags(3, EINVAL);
  ExpectFlags(3 | kNonBlock, EINVAL);
}

void TestFlagsRefuseEveryOtherFlag() {
  ExpectFlags(0100, EINVAL);      // O_CREAT
  ExpectFlags(0400, EINVAL);      // O_NOCTTY
  ExpectFlags(01000, EINVAL);     // O_TRUNC
  ExpectFlags(02000, EINVAL);     // O_APPEND
  ExpectFlags(02000000, EINVAL);  // O_CLOEXEC
  ExpectFlags(0200000, EINVAL);   // O_DIRECTORY
  ExpectFlags(0x80000000U, EINVAL);
  ExpectFlags(2 | 0400000, EINVAL);  // O_NOFOLLOW
}

void TestAPathInTheDevicesFolderResolvesToItself() {
  const FakeTree tree = Devices();
  ExpectResolved(tree, "/virtual/devices/dri/card0",
                 "/virtual/devices/dri/card0");
  ExpectResolved(tree, "/virtual/devices", "/virtual/devices");
}

void TestExtraSlashesDotsAndDotDotsAreWorkedOut() {
  const FakeTree tree = Devices();
  ExpectResolved(tree, "//virtual///devices/./dri//card0/",
                 "/virtual/devices/dri/card0");
  ExpectResolved(tree, "/virtual/devices/dri/../input/event3",
                 "/virtual/devices/input/event3");
  ExpectResolved(tree, "/virtual/devices/dri/card0/..", "/virtual/devices/dri");
}

void TestLinksInsideTheDevicesFolderAreFollowed() {
  FakeTree tree = Devices();
  tree.Link("/virtual/devices/by-name", "/virtual/devices/dri");
  tree.Link("/virtual/devices/dri/main", "card0");
  tree.Link("/virtual/devices/up", "../devices/input");
  ExpectResolved(tree, "/virtual/devices/by-name/card0",
                 "/virtual/devices/dri/card0");
  ExpectResolved(tree, "/virtual/devices/dri/main",
                 "/virtual/devices/dri/card0");
  ExpectResolved(tree, "/virtual/devices/up/event3",
                 "/virtual/devices/input/event3");
}

void TestALinkToTheDevicesFolderItselfStaysInside() {
  FakeTree tree = Devices();
  tree.Link("/virtual/devices/self", "/virtual/devices");
  ExpectResolved(tree, "/virtual/devices/self", "/virtual/devices");
}

void TestAPathThatLeavesTheDevicesFolderIsRefused() {
  FakeTree tree = Devices();
  tree.Link("/virtual/devices/out", "/etc");
  tree.Link("/virtual/devices/up", "../..");
  ExpectRefused(tree, "/etc/passwd", EACCES);
  ExpectRefused(tree, "/virtual/devices/out/passwd", EACCES);
  ExpectRefused(tree, "/virtual/devices/up/etc/passwd", EACCES);
  ExpectRefused(tree, "/virtual/devices/../../etc/passwd", EACCES);
  ExpectRefused(tree, "/virtual/devices/..", EACCES);
  ExpectRefused(tree, "/virtual", EACCES);
  ExpectRefused(tree, "/virtual/devicesx", EACCES);
}

void ExpectRefusedReadingNothingFarAway(const FakeTree &tree,
                                        std::string_view path) {
  const TreeReader reader(tree);
  const auto resolved = ResolveDevicePath(path, kDevices, reader);
  CHECK(!resolved.has_value());
  if (!resolved) {
    CHECK(resolved.error() == EACCES);
  }
  CHECK(reader.ReadOnlyNearTheFolder());
}

void TestAPathOutsideTheDevicesFolderIsRefusedWithNoLinkReadThere() {
  FakeTree tree = Devices();
  tree.Add("/root/x");
  for (const char *path :
       {"/root/x/../../virtual/devices/input/event3", "/etc/passwd",
        "/virtual/devicesx", "/virtual", "/virtual/missing"}) {
    ExpectRefusedReadingNothingFarAway(tree, path);
  }
}

// By its components the path starts in the folder, but `..` takes it out and
// back again: nothing outside the folder, or above it, is read on the way.
void TestADotDotThatLeavesTheFolderReadsNothingOutsideIt() {
  FakeTree tree = Devices();
  tree.Add("/root/x");
  for (const char *path :
       {"/virtual/devices/../../root/x/../../virtual/devices/input/event3",
        "/virtual/devices/../../root/x", "/virtual/devices/../../root/x/..",
        "/virtual/devices/dri/../../../etc/passwd"}) {
    ExpectRefusedReadingNothingFarAway(tree, path);
  }
}

// A link that leads out of the folder is not followed to read what is there.
void TestALinkThatLeadsOutsideTheFolderIsNeverRead() {
  FakeTree tree = Devices();
  tree.Add("/root/x");
  tree.Link("/virtual/devices/out", "../../root/x");
  tree.Link("/virtual/devices/abs", "/root/x/../../virtual/devices/dri");
  tree.Link("/virtual/devices/dri/deep", "../../../root/x/../x");
  for (const char *path :
       {"/virtual/devices/out/card0", "/virtual/devices/abs/card0",
        "/virtual/devices/dri/deep"}) {
    ExpectRefusedReadingNothingFarAway(tree, path);
  }
}

void TestAPathThatIsNotAbsoluteIsRefused() {
  const FakeTree tree = Devices();
  ExpectRefused(tree, "virtual/devices/dri/card0", EACCES);
  ExpectRefused(tree, "", EACCES);
  ExpectRefused(tree, "./dri/card0", EACCES);
}

void TestTheAccessRowComesBeforeTheMissingRow() {
  const FakeTree tree = Devices();
  ExpectRefused(tree, "/etc/missing", EACCES);
  ExpectRefused(tree, "/missing/virtual/devices/dri/card0", EACCES);
  ExpectRefused(tree, "/virtual/missing", EACCES);
}

void TestSomethingMissingInsideTheDevicesFolderIsNotFound() {
  FakeTree tree = Devices();
  tree.Link("/virtual/devices/dangling", "missing");
  ExpectRefused(tree, "/virtual/devices/dri/card9", ENOENT);
  ExpectRefused(tree, "/virtual/devices/nothing/at/all", ENOENT);
  ExpectRefused(tree, "/virtual/devices/dangling", ENOENT);
  ExpectRefused(tree, "/virtual/devices/dri/card9/..", ENOENT);
}

void TestAnEntryUnderAPlainFileIsNotFound() {
  FakeTree tree = Devices();
  tree.Fail("/virtual/devices/dri/card0/x", ENOTDIR);
  ExpectRefused(tree, "/virtual/devices/dri/card0/x", ENOENT);
}

void TestAReadThatFailsForAnotherReasonGivesItsErrno() {
  FakeTree tree = Devices();
  tree.Fail("/virtual/devices/dri", EIO);
  ExpectRefused(tree, "/virtual/devices/dri/card0", EIO);
}

// A chain of `count` links, each pointing at the next, the last at card0.
FakeTree Chain(int count) {
  FakeTree tree = Devices();
  for (int i = 1; i < count; ++i) {
    tree.Link("/virtual/devices/l" + std::to_string(i),
              "/virtual/devices/l" + std::to_string(i + 1));
  }
  tree.Link("/virtual/devices/l" + std::to_string(count),
            "/virtual/devices/dri/card0");
  return tree;
}

void TestAtMostFortyLinksAreFollowed() {
  ExpectResolved(Chain(40), "/virtual/devices/l1",
                 "/virtual/devices/dri/card0");
  ExpectRefused(Chain(41), "/virtual/devices/l1", EACCES);
}

void TestALinkLoopIsRefused() {
  FakeTree tree = Devices();
  tree.Link("/virtual/devices/a", "b");
  tree.Link("/virtual/devices/b", "a");
  tree.Link("/virtual/devices/self", "self");
  ExpectRefused(tree, "/virtual/devices/a", EACCES);
  ExpectRefused(tree, "/virtual/devices/self", EACCES);
}

DeviceFacts Facts(bool character, std::optional<DeviceLink> link) {
  DeviceFacts facts;
  facts.path = "/virtual/devices/x";
  facts.character_device = character;
  facts.link = std::move(link);
  return facts;
}

void ExpectAllowed(const DeviceFacts &facts,
                   std::optional<DeviceKind> expected) {
  CHECK(IsAllowedDevice(facts) == expected);
}

void TestAScreenIsAllowedAsAScreen() {
  ExpectAllowed(Facts(true, DeviceLink{.subsystem = "drm", .sysname = "card0"}),
                DeviceKind::kScreen);
  ExpectAllowed(
      Facts(true, DeviceLink{.subsystem = "drm", .sysname = "card12"}),
      DeviceKind::kScreen);
}

void TestAnEventDeviceIsAllowedAsInput() {
  ExpectAllowed(
      Facts(true, DeviceLink{.subsystem = "input", .sysname = "event3"}),
      DeviceKind::kInput);
}

void TestOtherCharacterDevicesAreNotAllowed() {
  ExpectAllowed(
      Facts(true, DeviceLink{.subsystem = "drm", .sysname = "renderD128"}),
      std::nullopt);
  ExpectAllowed(
      Facts(true, DeviceLink{.subsystem = "input", .sysname = "mouse0"}),
      std::nullopt);
  ExpectAllowed(
      Facts(true, DeviceLink{.subsystem = "input", .sysname = "card0"}),
      std::nullopt);
  ExpectAllowed(Facts(true, DeviceLink{.subsystem = "tty", .sysname = "tty0"}),
                std::nullopt);
  ExpectAllowed(Facts(true, std::nullopt), std::nullopt);
}

void TestWhatIsNotACharacterDeviceIsNotAllowed() {
  ExpectAllowed(
      Facts(false, DeviceLink{.subsystem = "drm", .sysname = "card0"}),
      std::nullopt);
  ExpectAllowed(
      Facts(false, DeviceLink{.subsystem = "input", .sysname = "event3"}),
      std::nullopt);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestFlagsAllowEachAccessModeAndNonblock();
  TestFlagsRefuseBothAccessModeBits();
  TestFlagsRefuseEveryOtherFlag();
  TestAPathInTheDevicesFolderResolvesToItself();
  TestExtraSlashesDotsAndDotDotsAreWorkedOut();
  TestLinksInsideTheDevicesFolderAreFollowed();
  TestALinkToTheDevicesFolderItselfStaysInside();
  TestAPathThatLeavesTheDevicesFolderIsRefused();
  TestAPathOutsideTheDevicesFolderIsRefusedWithNoLinkReadThere();
  TestADotDotThatLeavesTheFolderReadsNothingOutsideIt();
  TestALinkThatLeadsOutsideTheFolderIsNeverRead();
  TestAPathThatIsNotAbsoluteIsRefused();
  TestTheAccessRowComesBeforeTheMissingRow();
  TestSomethingMissingInsideTheDevicesFolderIsNotFound();
  TestAnEntryUnderAPlainFileIsNotFound();
  TestAReadThatFailsForAnotherReasonGivesItsErrno();
  TestAtMostFortyLinksAreFollowed();
  TestALinkLoopIsRefused();
  TestAScreenIsAllowedAsAScreen();
  TestAnEventDeviceIsAllowedAsInput();
  TestOtherCharacterDevicesAreNotAllowed();
  TestWhatIsNotACharacterDeviceIsNotAllowed();
  return check_status();
}
