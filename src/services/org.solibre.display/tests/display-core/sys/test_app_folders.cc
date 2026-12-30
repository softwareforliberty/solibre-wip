// Covers: desktop R6
//
// The applications folders as the core reads them: each bundle's entry, and
// its manifest read with no symlink followed, never waiting on a FIFO and
// never past 4 KiB and a byte. Over scratch trees.
#include "sys/app_folders.h"

#include <algorithm>
#include <cerrno>
#include <expected>
#include <fstream>
#include <string>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "core/found_apps.h"
#include "core/manifest.h"

// The counts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::BundleEntry;
using solibre::display::BundleRoot;
using solibre::display::kMaxManifestBytes;
using solibre::display::ListBundles;
using solibre::testing::Expect;
using solibre::testing::ScratchTree;

void Put(const ScratchTree &tree, const std::string &relative,
         const std::string &text) {
  if (const auto slash = relative.rfind('/'); slash != std::string::npos) {
    tree.Dir(relative.substr(0, slash));
  }
  std::ofstream(tree.Root() + "/" + relative) << text;
}

// The entry of that name, or a blank one that no check will like.
const BundleEntry &Named(const std::vector<BundleEntry> &entries,
                         const std::string &name) {
  static const BundleEntry kMissing{
      .root = BundleRoot::kEdition,
      .name = "missing",
      .folder = false,
      .manifest = std::unexpected(std::string("missing"))};
  const auto found = std::ranges::find(entries, name, &BundleEntry::name);
  return found == entries.end() ? kMissing : *found;
}

// Why the manifest could not be read, or nothing when it was.
std::string Problem(const BundleEntry &entry) {
  return entry.manifest ? std::string() : entry.manifest.error();
}

// The first entry, or a blank one.
const BundleEntry &First(const std::vector<BundleEntry> &entries) {
  return entries.empty() ? Named(entries, "") : entries.front();
}

void TestAFolderGivesItsManifestAndTheRootItWasGiven(const ScratchTree &tree) {
  Put(tree, "one.app/manifest.kdl", "text");
  const auto entries = ListBundles(tree.Root(), BundleRoot::kMachine);
  Expect(entries.size() == 1);
  Expect(First(entries).name == "one.app" && First(entries).folder);
  Expect(First(entries).root == BundleRoot::kMachine);
  Expect(First(entries).manifest.has_value() &&
         First(entries).manifest.value_or("") == "text");
}

void TestEntriesNotNamedAppAreLeftOut(const ScratchTree &tree) {
  Put(tree, "notes.txt", "x");
  Put(tree, "x.apps/manifest.kdl", "x");
  Expect(ListBundles(tree.Root(), BundleRoot::kEdition).empty());
}

void TestAMissingFolderGivesNothing(const ScratchTree &tree) {
  Expect(ListBundles(tree.Root() + "/none", BundleRoot::kEdition).empty());
}

void TestAFileOrALinkNamedAppIsNoFolder(const ScratchTree &tree) {
  Put(tree, "file.app", "x");
  tree.Dir("real");
  tree.Link("link.app", tree.Root() + "/real");
  const auto entries = ListBundles(tree.Root(), BundleRoot::kEdition);
  Expect(entries.size() == 2);
  Expect(Named(entries, "file.app").name == "file.app" &&
         !Named(entries, "file.app").folder);
  Expect(Named(entries, "link.app").name == "link.app" &&
         !Named(entries, "link.app").folder);
}

void TestAFolderWithNoManifestGivesTheReason(const ScratchTree &tree) {
  tree.Dir("empty.app");
  const auto entries = ListBundles(tree.Root(), BundleRoot::kEdition);
  Expect(entries.size() == 1 && !First(entries).manifest.has_value());
  Expect(Problem(First(entries)) == "No such file or directory");
}

void TestALinkedManifestIsNotFollowed(const ScratchTree &tree) {
  Put(tree, "elsewhere", "text");
  tree.Dir("link.app");
  tree.Link("link.app/manifest.kdl", tree.Root() + "/elsewhere");
  const auto entries = ListBundles(tree.Root(), BundleRoot::kEdition);
  Expect(entries.size() == 1 && !First(entries).manifest.has_value());
}

void TestAFifoManifestIsRefusedWithoutWaiting(const ScratchTree &tree) {
  tree.Dir("fifo.app");
  tree.Fifo("fifo.app/manifest.kdl");
  const auto entries = ListBundles(tree.Root(), BundleRoot::kEdition);
  Expect(entries.size() == 1 && !First(entries).manifest.has_value());
  Expect(Problem(First(entries)) == "not a regular file");
}

void TestAManifestIsReadToOneByteOverTheLimit(const ScratchTree &tree) {
  Put(tree, "big.app/manifest.kdl", std::string(kMaxManifestBytes * 3, 'x'));
  Put(tree, "fit.app/manifest.kdl", std::string(kMaxManifestBytes, 'x'));
  const auto entries = ListBundles(tree.Root(), BundleRoot::kEdition);
  const auto &big = Named(entries, "big.app").manifest;
  const auto &fit = Named(entries, "fit.app").manifest;
  Expect(big.has_value() && big->size() == kMaxManifestBytes + 1);
  Expect(fit.has_value() && fit->size() == kMaxManifestBytes);
}

void TestANameOver128BytesIsListedButItsManifestIsNotRead(
    const ScratchTree &tree) {
  const std::string name = std::string(125, 'a') + ".app";
  Put(tree, name + "/manifest.kdl", "text");
  const auto entries = ListBundles(tree.Root(), BundleRoot::kEdition);
  Expect(entries.size() == 1 && First(entries).folder);
  Expect(!First(entries).manifest.has_value() ||
         First(entries).manifest->empty());
}

void TestANameOf128BytesHasItsManifestRead(const ScratchTree &tree) {
  const std::string name = std::string(124, 'a') + ".app";
  Put(tree, name + "/manifest.kdl", "text");
  const auto entries = ListBundles(tree.Root(), BundleRoot::kEdition);
  Expect(entries.size() == 1 && First(entries).folder);
  Expect(First(entries).manifest.value_or("") == "text");
}

// An `errno` left by an earlier call that was interrupted is not an
// interrupted read.
void TestAStaleInterruptedErrnoIsNotAnInterruptedRead(const ScratchTree &tree) {
  Put(tree, "one.app/manifest.kdl", "text");
  errno = EINTR;
  const auto entries = ListBundles(tree.Root(), BundleRoot::kEdition);
  Expect(First(entries).manifest.value_or("") == "text");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  solibre::testing::RunTreeCases(
      argc, argv,
      {TestAFolderGivesItsManifestAndTheRootItWasGiven,
       TestEntriesNotNamedAppAreLeftOut, TestAMissingFolderGivesNothing,
       TestAFileOrALinkNamedAppIsNoFolder,
       TestAFolderWithNoManifestGivesTheReason,
       TestALinkedManifestIsNotFollowed,
       TestAFifoManifestIsRefusedWithoutWaiting,
       TestAManifestIsReadToOneByteOverTheLimit,
       TestANameOver128BytesIsListedButItsManifestIsNotRead,
       TestANameOf128BytesHasItsManifestRead,
       TestAStaleInterruptedErrnoIsNotAnInterruptedRead});
  return check_status();
}
