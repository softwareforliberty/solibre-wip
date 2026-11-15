// Covers: display-core R3
//
// The helper socket over real sockets in the test's scratch folder: bound
// with its mode and group, listening, and accepted with the peer's uid. Its
// messages go through the shared transport, which test_transport covers.
#include "sys/listener.h"

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <expected>
#include <string>
#include <utility>

#include "../../../support/check.h"
#include "../../scratch_tree.h"
#include "shared/unique_fd.h"
#include "socket_client.h"

// The values below are the spec's own: the socket's modes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Accept;
using solibre::display::Bind;
using solibre::display::ConnectTo;
using solibre::display::Listen;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::UniqueFd;

// A listening socket at `socket` in the tree, and a client connected to it.
struct Pair {
  UniqueFd listener;
  UniqueFd client;
};

Pair Connected(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  auto bound = Bind(path, 0660, ::getgid());
  CHECK(bound.has_value());
  if (!bound) {
    return Pair{};
  }
  CHECK(Listen(bound->Get()).has_value());
  Pair pair{std::move(*bound), ConnectTo(path)};
  CHECK(pair.client.Valid());
  return pair;
}

void TestBindMakesTheSocketWithItsModeAndGroup(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const auto bound = Bind(path, 0640, ::getgid());
  CHECK(bound.has_value());
  struct stat info {};
  CHECK(::lstat(path.c_str(), &info) == 0);
  CHECK(S_ISSOCK(info.st_mode));
  CHECK((info.st_mode & 07777U) == 0640);
  CHECK(info.st_gid == ::getgid());
}

void TestBindRefusesAPathThatCannotBeBound(const ScratchTree &tree) {
  const auto long_path =
      Bind(tree.Root() + "/" + std::string(200, 'x'), 0660, ::getgid());
  CHECK(!long_path.has_value());
  if (!long_path) {
    CHECK(long_path.error() == ENAMETOOLONG);
  }
  const auto missing = Bind(tree.Root() + "/none/socket", 0660, ::getgid());
  CHECK(!missing.has_value());
  if (!missing) {
    CHECK(missing.error() == ENOENT);
  }
}

void TestBindRefusesAPathThatHoldsSomething(const ScratchTree &tree) {
  tree.File("socket");
  const auto bound = Bind(tree.Root() + "/socket", 0660, ::getgid());
  CHECK(!bound.has_value());
  if (!bound) {
    CHECK(bound.error() == EADDRINUSE);
  }
}

void TestAcceptGivesThePeersUid(const ScratchTree &tree) {
  const Pair pair = Connected(tree);
  const auto accepted = Accept(pair.listener.Get());
  CHECK(accepted.has_value());
  if (accepted) {
    CHECK(accepted->fd.Valid());
    CHECK(accepted->uid == ::getuid());
  }
}

void TestListenFailsOnASocketThatIsNoListener(
    [[maybe_unused]] const ScratchTree &tree) {
  const UniqueFd plain(::socket(AF_UNIX, SOCK_DGRAM, 0));
  const auto result = Listen(plain.Get());
  CHECK(!result.has_value());
}

// The longest path a socket address holds: its name field less the NUL.
constexpr std::size_t kLongestSocketPath = sizeof(sockaddr_un::sun_path) - 1;

// A path in the tree that is `length` bytes long.
std::string PathOfLength(const ScratchTree &tree, std::size_t length) {
  const std::string base = tree.Root() + "/";
  return base + std::string(length - base.size(), 's');
}

void TestBindTakesAPathOfTheLongestLengthAndRefusesOneByteMore(
    const ScratchTree &tree) {
  const auto longest =
      Bind(PathOfLength(tree, kLongestSocketPath), 0660, ::getgid());
  CHECK(longest.has_value());
  const auto too_long =
      Bind(PathOfLength(tree, kLongestSocketPath + 1), 0660, ::getgid());
  CHECK(!too_long.has_value());
  if (!too_long) {
    CHECK(too_long.error() == ENAMETOOLONG);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestBindMakesTheSocketWithItsModeAndGroup,
       TestBindRefusesAPathThatCannotBeBound,
       TestBindRefusesAPathThatHoldsSomething, TestAcceptGivesThePeersUid,
       TestListenFailsOnASocketThatIsNoListener,
       TestBindTakesAPathOfTheLongestLengthAndRefusesOneByteMore});
  return check_status();
}
