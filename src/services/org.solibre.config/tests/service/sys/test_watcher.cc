// Covers: config-service R30
//
// The watcher over scratch trees: what a hand edit, a rename, a delete and a
// folder's own move or delete tell it, and that each descriptor and path is
// dropped when it should be.
#include "service/sys/watcher.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "files.h"
#include "service/core/layout.h"
#include "service/core/ports.h"

// The counts below are the kernel's own queue length and the spec's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace fs = std::filesystem;

using solibre::config::Address;
using solibre::config::Layout;
using solibre::config::ScopeRoots;
using solibre::config::Watcher;
using solibre::config::testing::Put;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

Address Config(const std::string &name = "settings", int version = 1) {
  Address address;
  address.app = "org.example";
  address.version = version;
  address.name = name;
  return address;
}

bool Has(const std::vector<Address> &addresses, const Address &address) {
  return std::ranges::find(addresses, address) != addresses.end();
}

// A watcher over a tree's `edition` folder, with a config's folders made.
struct Rig {
  explicit Rig(const ScratchTree &tree)
      : root(fs::path(tree.Root()) / "edition"),
        layout(ScopeRoots{.edition = root.string(),
                          .machine = (root / "../machine").string()}),
        watcher(Watcher::Create(layout).value()) {
    Put(Folder() / "settings.kdl", "first");
  }

  [[nodiscard]] fs::path Folder(int version = 1) const {
    return root / "org.example" / std::to_string(version);
  }
  [[nodiscard]] fs::path File(const std::string &name = "settings") const {
    return Folder() / (name + ".kdl");
  }

  // The members are the tests' to read.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  fs::path root;
  Layout layout;
  std::unique_ptr<Watcher> watcher;
  // NOLINTEND(misc-non-private-member-variables-in-classes)
};

void TestNothingIsGivenWhileNothingChanges(const ScratchTree &tree) {
  const Rig rig(tree);
  rig.watcher->Watch(Config());
  CHECK(rig.watcher->Drain().empty());
}

void TestAnInPlaceWriteGivesTheAddress(const ScratchTree &tree) {
  const Rig rig(tree);
  rig.watcher->Watch(Config());
  std::ofstream(rig.File(), std::ios::app) << "more";
  CHECK(Has(rig.watcher->Drain(), Config()));
  CHECK(rig.watcher->Drain().empty());
}

void TestARenameOverTheFileGivesTheAddress(const ScratchTree &tree) {
  const Rig rig(tree);
  rig.watcher->Watch(Config());
  Put(rig.Folder() / "settings.kdl.new", "second");
  CHECK(rig.watcher->Drain().empty());
  fs::rename(rig.Folder() / "settings.kdl.new", rig.File());
  CHECK(Has(rig.watcher->Drain(), Config()));
}

void TestADeleteOfTheFileGivesTheAddress(const ScratchTree &tree) {
  const Rig rig(tree);
  rig.watcher->Watch(Config());
  fs::remove(rig.File());
  CHECK(Has(rig.watcher->Drain(), Config()));
}

void TestAnotherFileOfTheFolderGivesNothing(const ScratchTree &tree) {
  const Rig rig(tree);
  rig.watcher->Watch(Config());
  Put(rig.File("other"), "x");
  Put(rig.Folder() / "settings.kdl.broken-20260101T000000Z", "x");
  CHECK(rig.watcher->Drain().empty());
}

void TestTheVersionFolderDeletedGivesTheAddress(const ScratchTree &tree) {
  const Rig rig(tree);
  rig.watcher->Watch(Config());
  fs::remove_all(rig.Folder());
  CHECK(Has(rig.watcher->Drain(), Config()));
}

void TestTheAppFolderDeletedGivesTheAddress(const ScratchTree &tree) {
  const Rig rig(tree);
  rig.watcher->Watch(Config());
  fs::remove_all(rig.root / "org.example");
  CHECK(Has(rig.watcher->Drain(), Config()));
}

void TestAnotherAppOrVersionGivesNothing(const ScratchTree &tree) {
  const Rig rig(tree);
  rig.watcher->Watch(Config());
  Put(rig.root / "org.other/1/settings.kdl", "x");
  Put(rig.root / "org.example/2/settings.kdl", "x");
  CHECK(rig.watcher->Drain().empty());
}

void TestAVersionFolderMovedAwayAndMadeAgainIsWatchedAfresh(
    const ScratchTree &tree) {
  const Rig rig(tree);
  const Address address = Config();
  rig.watcher->Watch(address);
  fs::rename(rig.Folder(), rig.root / "org.example/old");
  fs::create_directories(rig.Folder());
  CHECK(Has(rig.watcher->Drain(), address));
  // The registry watches again after the load that follows.
  rig.watcher->Watch(address);
  Put(rig.File(), "new folder's file");
  CHECK(Has(rig.watcher->Drain(), address));
  // The old folder is no longer watched.
  Put(rig.root / "org.example/old/settings.kdl", "old folder's file");
  CHECK(rig.watcher->Drain().empty());
}

// Watches two configs of one folder, and gives them.
std::pair<Address, Address> WatchTwo(const Rig &rig) {
  const Address first = Config("settings");
  const Address second = Config("other");
  rig.watcher->Watch(first);
  rig.watcher->Watch(second);
  return {first, second};
}

void TestAddressesShareTheFoldersTheyShare(const ScratchTree &tree) {
  const Rig rig(tree);
  const Address first = Config("settings");
  const Address second = Config("other");
  rig.watcher->Watch(first);
  CHECK(rig.watcher->DescriptorCount() == 3);
  rig.watcher->Watch(second);
  CHECK(rig.watcher->DescriptorCount() == 3);
  // A file's events concern its own config.
  Put(rig.File("other"), "x");
  const std::vector<Address> touched = rig.watcher->Drain();
  CHECK(Has(touched, second));
  CHECK(!Has(touched, first));
  // A folder's own delete concerns both.
  fs::remove_all(rig.Folder());
  const std::vector<Address> both = rig.watcher->Drain();
  CHECK(Has(both, first));
  CHECK(Has(both, second));
}

void TestOneUnwatchedKeepsWhatTheOtherNeeds(const ScratchTree &tree) {
  const Rig rig(tree);
  const auto [first, second] = WatchTwo(rig);
  rig.watcher->Unwatch(first);
  CHECK(rig.watcher->DescriptorCount() == 3);
  std::ofstream(rig.File(), std::ios::app) << "more";
  CHECK(rig.watcher->Drain().empty());
  Put(rig.File("other"), "x");
  CHECK(Has(rig.watcher->Drain(), second));
}

void TestEveryDescriptorIsDroppedWithItsLastAddress(const ScratchTree &tree) {
  const Rig rig(tree);
  rig.watcher->Watch(Config());
  rig.watcher->Watch(Config("other"));
  rig.watcher->Unwatch(Config());
  rig.watcher->Unwatch(Config("other"));
  CHECK(rig.watcher->DescriptorCount() == 0);
  fs::remove_all(rig.Folder());
  CHECK(rig.watcher->Drain().empty());
  // An address never watched is no trouble.
  rig.watcher->Unwatch(Config("never"));
}

void TestAFolderThatIsGoneDropsItsDescriptorAndThePathsNamingIt(
    const ScratchTree &tree) {
  const Rig rig(tree);
  rig.watcher->Watch(Config());
  CHECK(rig.watcher->DescriptorCount() == 3);
  fs::remove_all(rig.Folder());
  CHECK(Has(rig.watcher->Drain(), Config()));
  CHECK(rig.watcher->DescriptorCount() == 2);
  fs::remove_all(rig.root / "org.example");
  CHECK(Has(rig.watcher->Drain(), Config()));
  CHECK(rig.watcher->DescriptorCount() == 1);
}

void TestAPathThatCannotBeWatchedYetIsWatchedOnTheNextWatch(
    const ScratchTree &tree) {
  const Rig rig(tree);
  fs::remove_all(rig.root);
  rig.watcher->Watch(Config());
  CHECK(rig.watcher->DescriptorCount() == 0);
  Put(rig.File(), "x");
  rig.watcher->Watch(Config());
  CHECK(rig.watcher->DescriptorCount() == 3);
}

void TestALostEventGivesEveryWatchedAddress(const ScratchTree &tree) {
  const Rig rig(tree);
  const auto [first, second] = WatchTwo(rig);
  // More events than the kernel queues. A rename of one file back and forth
  // makes two events a call, and the kernel never merges a move's events (each
  // pair has a cookie of its own), where making that many files is slow.
  std::size_t queued = 16384;
  std::ifstream("/proc/sys/fs/inotify/max_queued_events") >> queued;
  const fs::path ping = rig.Folder() / "ping";
  const fs::path pong = rig.Folder() / "pong";
  Put(ping, "");
  for (std::size_t index = 0; index <= queued; index += 4) {
    fs::rename(ping, pong);
    fs::rename(pong, ping);
  }
  const std::vector<Address> touched = rig.watcher->Drain();
  CHECK(Has(touched, first));
  CHECK(Has(touched, second));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestNothingIsGivenWhileNothingChanges, TestAnInPlaceWriteGivesTheAddress,
       TestARenameOverTheFileGivesTheAddress,
       TestADeleteOfTheFileGivesTheAddress,
       TestAnotherFileOfTheFolderGivesNothing,
       TestTheVersionFolderDeletedGivesTheAddress,
       TestTheAppFolderDeletedGivesTheAddress,
       TestAnotherAppOrVersionGivesNothing,
       TestAVersionFolderMovedAwayAndMadeAgainIsWatchedAfresh,
       TestAddressesShareTheFoldersTheyShare,
       TestOneUnwatchedKeepsWhatTheOtherNeeds,
       TestEveryDescriptorIsDroppedWithItsLastAddress,
       TestAFolderThatIsGoneDropsItsDescriptorAndThePathsNamingIt,
       TestAPathThatCannotBeWatchedYetIsWatchedOnTheNextWatch,
       TestALostEventGivesEveryWatchedAddress});
  return check_status();
}
