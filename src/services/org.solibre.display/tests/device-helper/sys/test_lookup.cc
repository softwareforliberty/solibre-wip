// Covers: display-core R4; seat-helper-split R3, R5
//
// The helper's reads of links and device facts beneath a root folder
// descriptor, over fake trees in the test's scratch folder.
#include "sys/lookup.h"

#include <fcntl.h>
#include <sys/sysmacros.h>

#include <cerrno>
#include <optional>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "core/policy.h"
#include "kit/unique_fd.h"

namespace {

using solibre::display::DeviceFacts;
using solibre::display::Lookup;
using solibre::kit::UniqueFd;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

constexpr const char *kKernel = "kernel";
constexpr unsigned kMajor = 226;
constexpr unsigned kMinor = 7;

UniqueFd OpenRoot(const ScratchTree &tree) {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open(tree.Root().c_str(), O_RDONLY | O_DIRECTORY));
}

void ExpectTarget(const Lookup &lookup, const std::string &path,
                  const std::string &target) {
  const auto link = lookup.ReadLink(path);
  CHECK(link.has_value());
  if (!link) {
    return;
  }
  const std::optional<std::string> &read = *link;
  CHECK(read.has_value());
  if (read) {
    CHECK(*read == target);
  }
}

void ExpectNoLink(const Lookup &lookup, const std::string &path) {
  const auto link = lookup.ReadLink(path);
  CHECK(link.has_value());
  if (link) {
    CHECK(!link->has_value());
  }
}

void ExpectErrno(const Lookup &lookup, const std::string &path, int error) {
  const auto link = lookup.ReadLink(path);
  CHECK(!link.has_value());
  if (!link) {
    CHECK(link.error() == error);
  }
}

void TestReadLinkGivesTheTargetOfALink(const ScratchTree &tree) {
  tree.Link("a/link", "../b/target");
  tree.Link("a/absolute", "/elsewhere");
  const UniqueFd root = OpenRoot(tree);
  const Lookup lookup(root.Get(), kKernel);
  ExpectTarget(lookup, "/a/link", "../b/target");
  ExpectTarget(lookup, "/a/absolute", "/elsewhere");
}

void TestReadLinkGivesTheTargetOfABrokenLink(const ScratchTree &tree) {
  tree.Link("dangling", "nowhere");
  const UniqueFd root = OpenRoot(tree);
  ExpectTarget(Lookup(root.Get(), kKernel), "/dangling", "nowhere");
}

void TestReadLinkGivesNothingForAnEntryThatIsNoLink(const ScratchTree &tree) {
  tree.File("plain");
  tree.Dir("folder");
  const UniqueFd root = OpenRoot(tree);
  const Lookup lookup(root.Get(), kKernel);
  ExpectNoLink(lookup, "/plain");
  ExpectNoLink(lookup, "/folder");
}

void TestReadLinkGivesTheErrnoForAMissingEntry(const ScratchTree &tree) {
  tree.File("plain");
  const UniqueFd root = OpenRoot(tree);
  const Lookup lookup(root.Get(), kKernel);
  ExpectErrno(lookup, "/none", ENOENT);
  ExpectErrno(lookup, "/plain/x", ENOTDIR);
}

void TestReadLinkFollowsLinksOnTheWayToTheEntry(const ScratchTree &tree) {
  tree.Link("real/inner", "target");
  tree.Link("alias", "real");
  const UniqueFd root = OpenRoot(tree);
  ExpectTarget(Lookup(root.Get(), kKernel), "/alias/inner", "target");
}

void ExpectNoDevice(const Lookup &lookup, const std::string &path) {
  const auto facts = lookup.Describe(path);
  CHECK(facts.has_value());
  if (facts) {
    CHECK(facts->path == path);
    CHECK(!facts->character_device);
    CHECK(!facts->link.has_value());
  }
}

void TestDescribeToldAFileIsNoCharacterDevice(const ScratchTree &tree) {
  tree.File("dev/plain");
  tree.Fifo("dev/fifo");
  tree.Dir("dev/folder");
  const UniqueFd root = OpenRoot(tree);
  const Lookup lookup(root.Get(), kKernel);
  ExpectNoDevice(lookup, "/dev/plain");
  ExpectNoDevice(lookup, "/dev/fifo");
  ExpectNoDevice(lookup, "/dev/folder");
}

void TestDescribeGivesTheErrnoForAMissingEntry(const ScratchTree &tree) {
  const UniqueFd root = OpenRoot(tree);
  const auto facts = Lookup(root.Get(), kKernel).Describe("/dev/none");
  CHECK(!facts.has_value());
  if (!facts) {
    CHECK(facts.error() == ENOENT);
  }
}

// A character device with the kernel's links that name its subsystem and
// sysname; false when this process may not make the node.
bool MakeScreen(const ScratchTree &tree) {
  const std::string char_link = "kernel/dev/char/226:7";
  tree.Link(char_link, "../../devices/pci0/drm/card7");
  tree.File("kernel/devices/pci0/drm/card7/uevent");
  tree.Link("kernel/devices/pci0/drm/card7/subsystem", "../../../../class/drm");
  return tree.CharDevice("dev/dri/card7", kMajor, kMinor);
}

void ExpectScreenFacts(const DeviceFacts &facts) {
  CHECK(facts.character_device);
  CHECK(facts.rdev == makedev(kMajor, kMinor));
  CHECK(facts.link.has_value());
  if (facts.link) {
    CHECK(facts.link->subsystem == "drm");
    CHECK(facts.link->sysname == "card7");
  }
}

void TestDescribeNamesTheSubsystemAndSysnameOfACharacterDevice(
    const ScratchTree &tree) {
  CHECK(MakeScreen(tree));
  const UniqueFd root = OpenRoot(tree);
  const auto facts = Lookup(root.Get(), kKernel).Describe("/dev/dri/card7");
  CHECK(facts.has_value());
  if (facts) {
    ExpectScreenFacts(*facts);
  }
}

void TestDescribeGivesNoLinkWhenTheKernelHasNone(const ScratchTree &tree) {
  CHECK(tree.CharDevice("dev/lone", kMajor, kMinor));
  const UniqueFd root = OpenRoot(tree);
  const auto facts = Lookup(root.Get(), kKernel).Describe("/dev/lone");
  CHECK(facts.has_value());
  if (facts) {
    CHECK(facts->character_device);
    CHECK(!facts->link.has_value());
  }
}

void TestDescribeGivesNoLinkWithoutASubsystemLink(const ScratchTree &tree) {
  tree.Link("kernel/dev/char/226:7", "../../devices/pci0/drm/card7");
  tree.File("kernel/devices/pci0/drm/card7/uevent");
  CHECK(tree.CharDevice("dev/dri/card7", kMajor, kMinor));
  const UniqueFd root = OpenRoot(tree);
  const auto facts = Lookup(root.Get(), kKernel).Describe("/dev/dri/card7");
  CHECK(facts.has_value());
  if (facts) {
    CHECK(!facts->link.has_value());
  }
}

void TestDescribeDoesNotFollowALinkToADevice(const ScratchTree &tree) {
  CHECK(MakeScreen(tree));
  tree.Link("dev/alias", "dri/card7");
  const UniqueFd root = OpenRoot(tree);
  const auto facts = Lookup(root.Get(), kKernel).Describe("/dev/alias");
  CHECK(facts.has_value());
  if (facts) {
    CHECK(!facts->character_device);
  }
}

}  // namespace

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestReadLinkGivesTheTargetOfALink,
                TestReadLinkGivesTheTargetOfABrokenLink,
                TestReadLinkGivesNothingForAnEntryThatIsNoLink,
                TestReadLinkGivesTheErrnoForAMissingEntry,
                TestReadLinkFollowsLinksOnTheWayToTheEntry,
                TestDescribeToldAFileIsNoCharacterDevice,
                TestDescribeGivesTheErrnoForAMissingEntry,
                TestDescribeNamesTheSubsystemAndSysnameOfACharacterDevice,
                TestDescribeGivesNoLinkWhenTheKernelHasNone,
                TestDescribeGivesNoLinkWithoutASubsystemLink,
                TestDescribeDoesNotFollowALinkToADevice});
  return check_status();
}
