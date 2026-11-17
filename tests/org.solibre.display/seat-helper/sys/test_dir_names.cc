// Covers: scene-workers R13, R14
//
// The names inside a folder, read with getdents: every kind of entry, the dot
// names left out, a folder larger than one read, and the errno when the
// descriptor is no folder.
#include "sys/dir_names.h"

#include <fcntl.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <string>
#include <vector>

#include "../../../support/check.h"
#include "../../scratch_tree.h"
#include "shared/unique_fd.h"

namespace {

using solibre::display::NamesIn;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::UniqueFd;

// More names than one read of the kernel's records holds.
constexpr int kManyNames = 600;

UniqueFd Open(const ScratchTree &tree, const std::string &relative) {
  const std::string path = tree.Root() + "/" + relative;
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open(path.c_str(), O_RDONLY | O_DIRECTORY));
}

std::vector<std::string> Sorted(std::vector<std::string> names) {
  std::ranges::sort(names);
  return names;
}

void TestEveryKindOfEntryIsNamedAndTheDotNamesAreNot(const ScratchTree &tree) {
  tree.File("d/file");
  tree.File("d/.hidden");
  tree.Dir("d/sub");
  tree.Fifo("d/fifo");
  tree.Link("d/link", "nowhere");
  const UniqueFd folder = Open(tree, "d");
  const auto names = NamesIn(folder.Get());
  CHECK(names.has_value());
  CHECK((Sorted(*names) ==
         std::vector<std::string>{".hidden", "fifo", "file", "link", "sub"}));
}

void TestAnEmptyFolderHasNoNames(const ScratchTree &tree) {
  tree.Dir("d");
  const UniqueFd folder = Open(tree, "d");
  const auto names = NamesIn(folder.Get());
  CHECK(names.has_value());
  CHECK(names->empty());
}

void TestAFolderLargerThanOneReadIsNamedWhole(const ScratchTree &tree) {
  for (int i = 0; i < kManyNames; ++i) {
    tree.File("d/a-rather-long-file-name-to-fill-the-buffer-" +
              std::to_string(i));
  }
  const UniqueFd folder = Open(tree, "d");
  const auto names = NamesIn(folder.Get());
  CHECK(names.has_value());
  CHECK(names->size() == static_cast<std::size_t>(kManyNames));
}

void TestTheDescriptorIsLeftOpenAndItsPlaceKept(const ScratchTree &tree) {
  tree.File("d/one");
  const UniqueFd folder = Open(tree, "d");
  CHECK(NamesIn(folder.Get())->size() == 1);
  CHECK(NamesIn(folder.Get())->size() == 1);
}

void TestADescriptorThatIsNoFolderGivesItsErrno(const ScratchTree &tree) {
  tree.File("plain");
  const std::string path = tree.Root() + "/plain";
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const UniqueFd file(::open(path.c_str(), O_RDONLY));
  const auto names = NamesIn(file.Get());
  CHECK(!names.has_value());
  CHECK(names.error() == ENOTDIR);
  CHECK(NamesIn(-1).error() == EBADF);
}

}  // namespace

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestEveryKindOfEntryIsNamedAndTheDotNamesAreNot,
       TestAnEmptyFolderHasNoNames, TestAFolderLargerThanOneReadIsNamedWhole,
       TestTheDescriptorIsLeftOpenAndItsPlaceKept,
       TestADescriptorThatIsNoFolderGivesItsErrno});
  return check_status();
}
