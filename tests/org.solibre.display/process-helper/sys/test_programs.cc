// Covers: seat-helper-split R14
//
// The process helper's open of the two programs it starts: a path descriptor
// that closes on exec, and the errno of a path that is not there.
#include "sys/programs.h"

#include <fcntl.h>

#include <cerrno>

#include "../../../support/check.h"
#include "../../../support/cxx/scratch_tree.h"

namespace {

using solibre::display::OpenProgram;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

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

}  // namespace

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestOpenProgramGivesAPathDescriptorThatCloses,
                TestOpenProgramGivesTheErrnoOfAPathThatIsNotThere});
  return check_status();
}
