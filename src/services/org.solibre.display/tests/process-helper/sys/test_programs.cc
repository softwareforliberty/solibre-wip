// Covers: seat-helper-split R14; desktop R10
//
// The process helper's open of the two programs it starts: a path descriptor
// that closes on exec, and the errno of a path that is not there; and the
// open of an app's entry, which follows no symlink and wants a regular file.
#include "sys/programs.h"

#include <fcntl.h>
#include <linux/openat2.h>

#include <cerrno>
#include <expected>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "kit/unique_fd.h"

namespace {

using solibre::display::OpenProgram;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

// The entry of an app: the open that follows no symlink (desktop R10).
std::expected<solibre::kit::UniqueFd, int> OpenEntry(const std::string &path) {
  return OpenProgram(path, RESOLVE_NO_SYMLINKS);
}

void ExpectError(const std::expected<solibre::kit::UniqueFd, int> &opened,
                 int error) {
  CHECK(!opened.has_value());
  if (!opened) {
    CHECK(opened.error() == error);
  }
}

void TestOpenProgramGivesAPathDescriptorThatCloses(const ScratchTree &tree) {
  tree.File("program");
  const auto program = OpenProgram(tree.Root() + "/program");
  CHECK(program.has_value());
  if (program) {
    // fcntl is variadic in its C declaration.
    // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    const int flags = ::fcntl(program->Get(), F_GETFL);
    CHECK((flags & O_PATH) != 0);
    CHECK((::fcntl(program->Get(), F_GETFD) & FD_CLOEXEC) != 0);
    // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  }
}

void TestOpenProgramGivesTheErrnoOfAPathThatIsNotThere(
    const ScratchTree &tree) {
  const auto program = OpenProgram(tree.Root() + "/none");
  CHECK(!program.has_value());
  if (!program) {
    CHECK(program.error() == ENOENT);
  }
}

// Covers: desktop R10
void TestAnEntryThatIsARegularFileIsOpenedAsAClosingPathDescriptor(
    const ScratchTree &tree) {
  tree.File("one.app/run");
  const auto entry = OpenEntry(tree.Root() + "/one.app/run");
  CHECK(entry.has_value());
  if (entry) {
    // fcntl is variadic in its C declaration.
    // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    CHECK((::fcntl(entry->Get(), F_GETFL) & O_PATH) != 0);
    CHECK((::fcntl(entry->Get(), F_GETFD) & FD_CLOEXEC) != 0);
    // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  }
}

// Covers: desktop R10
void TestASymlinkAnywhereInThePathGivesEloop(const ScratchTree &tree) {
  tree.File("real.app/run");
  tree.Link("link.app", "real.app");
  tree.Link("one.app/run", "../real.app/run");
  const std::string root = tree.Root();
  ExpectError(OpenEntry(root + "/link.app/run"), ELOOP);
  ExpectError(OpenEntry(root + "/one.app/run"), ELOOP);
}

// Covers: desktop R10
void TestAnEntryThatIsNotARegularFileGivesEacces(const ScratchTree &tree) {
  tree.Dir("one.app/run");
  tree.Fifo("one.app/pipe");
  ExpectError(OpenEntry(tree.Root() + "/one.app/run"), EACCES);
  ExpectError(OpenEntry(tree.Root() + "/one.app/pipe"), EACCES);
}

// Covers: desktop R10
void TestAMissingEntryOrFolderGivesEnoent(const ScratchTree &tree) {
  tree.Dir("one.app");
  ExpectError(OpenEntry(tree.Root() + "/one.app/run"), ENOENT);
  ExpectError(OpenEntry(tree.Root() + "/none.app/run"), ENOENT);
}

}  // namespace

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestOpenProgramGivesAPathDescriptorThatCloses,
                TestOpenProgramGivesTheErrnoOfAPathThatIsNotThere,
                TestAnEntryThatIsARegularFileIsOpenedAsAClosingPathDescriptor,
                TestASymlinkAnywhereInThePathGivesEloop,
                TestAnEntryThatIsNotARegularFileGivesEacces,
                TestAMissingEntryOrFolderGivesEnoent});
  return check_status();
}
