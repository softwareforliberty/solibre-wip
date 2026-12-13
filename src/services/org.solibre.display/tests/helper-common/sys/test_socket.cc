// Covers: seat-helper-split R2, R8
//
// A helper's socket over real sockets in the test's scratch folder: a folder
// at its path is refused, anything else there is replaced, and the mode is
// 0660 whatever umask the helper started under, with that umask put back.
#include "helper-common/sys/socket.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include <cerrno>
#include <cstddef>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "kit/unique_fd.h"
#include "shared/transport.h"

// The values below are the spec's own: the socket's modes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::BindHelperSocket;
using solibre::display::ConnectTo;
using solibre::display::Listen;
using solibre::display::SocketError;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

mode_t ModeOf(const std::string &path) {
  struct stat info {};
  Expect(::lstat(path.c_str(), &info) == 0);
  return info.st_mode;
}

void TestAFolderAtThePathGivesIsAFolderAndIsLeftAlone(const ScratchTree &tree) {
  tree.Dir("socket");
  const auto bound = BindHelperSocket(tree.Root() + "/socket");
  Expect(!bound.has_value());
  if (!bound) {
    Expect(bound.error().kind == SocketError::Kind::kIsAFolder);
  }
  Expect(S_ISDIR(ModeOf(tree.Root() + "/socket")));
}

void TestAStaleSocketIsReplaced(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const auto first = BindHelperSocket(path);
  Expect(first.has_value());
  struct stat before {};
  Expect(::lstat(path.c_str(), &before) == 0);
  // The first one is still bound, as a crashed helper's socket is left.
  const auto second = BindHelperSocket(path);
  Expect(second.has_value());
  struct stat after {};
  Expect(::lstat(path.c_str(), &after) == 0);
  Expect(S_ISSOCK(after.st_mode));
  // It is a new file: the old one's number is not the new one's, or its device.
  Expect(after.st_ino != before.st_ino);
}

void TestAFileOrALinkAtThePathIsReplaced(const ScratchTree &tree) {
  tree.File("socket");
  Expect(BindHelperSocket(tree.Root() + "/socket").has_value());
  Expect(S_ISSOCK(ModeOf(tree.Root() + "/socket")));
  tree.File("target");
  tree.Link("link", "target");
  Expect(BindHelperSocket(tree.Root() + "/link").has_value());
  Expect(S_ISSOCK(ModeOf(tree.Root() + "/link")));
  // The link was replaced, not followed.
  Expect(S_ISREG(ModeOf(tree.Root() + "/target")));
}

void TestTheModeIsRw0660UnderAnyUmaskAndTheUmaskIsPutBack(
    const ScratchTree &tree) {
  for (const mode_t umask_before : {mode_t{0}, mode_t{022}, mode_t{077}}) {
    ::umask(umask_before);
    const std::string path = tree.Root() + "/socket";
    const auto bound = BindHelperSocket(path);
    Expect(bound.has_value());
    Expect((ModeOf(path) & 07777U) == 0660);
    const mode_t restored = ::umask(0);
    Expect(restored == umask_before);
  }
  ::umask(022);
}

void TestTheSocketIsNonBlocking(const ScratchTree &tree) {
  const auto bound = BindHelperSocket(tree.Root() + "/socket");
  Expect(bound.has_value());
  if (bound) {
    // fcntl is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    Expect((::fcntl(bound->Get(), F_GETFL) & O_NONBLOCK) != 0);
  }
}

void TestAPathThatCannotBeBoundGivesTheErrno(const ScratchTree &tree) {
  const auto long_path =
      BindHelperSocket(tree.Root() + "/" + std::string(200, 'x'));
  Expect(!long_path.has_value());
  if (!long_path) {
    Expect(long_path.error().kind == SocketError::Kind::kFailed);
    Expect(long_path.error().error == ENAMETOOLONG);
  }
  const auto missing = BindHelperSocket(tree.Root() + "/none/socket");
  Expect(!missing.has_value());
  if (!missing) {
    Expect(missing.error().kind == SocketError::Kind::kFailed);
    Expect(missing.error().error == ENOENT);
  }
}

void TestListenAcceptsAConnectionAndFailsOnASocketThatIsNoListener(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const auto bound = BindHelperSocket(path);
  Expect(bound.has_value());
  if (bound) {
    Expect(Listen(bound->Get()).has_value());
    Expect(ConnectTo(path).has_value());
  }
  const UniqueFd plain(::socket(AF_UNIX, SOCK_DGRAM, 0));
  Expect(!Listen(plain.Get()).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestAFolderAtThePathGivesIsAFolderAndIsLeftAlone,
       TestAStaleSocketIsReplaced, TestAFileOrALinkAtThePathIsReplaced,
       TestTheModeIsRw0660UnderAnyUmaskAndTheUmaskIsPutBack,
       TestTheSocketIsNonBlocking, TestAPathThatCannotBeBoundGivesTheErrno,
       TestListenAcceptsAConnectionAndFailsOnASocketThatIsNoListener});
  return check_status();
}
