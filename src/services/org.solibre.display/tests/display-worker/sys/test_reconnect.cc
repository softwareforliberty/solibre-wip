// Covers: scene-workers R33
//
// The reconnect socket: bound with the group's mode only, over any stale
// entry, and accepted on only from the display's uid.
#include "sys/reconnect.h"

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <string>
#include <utility>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "../../socket_client.h"
#include "kit/unique_fd.h"

// The modes are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AcceptCore;
using solibre::display::BindReconnect;
using solibre::display::ConnectWithLimit;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

std::string PathOf(const ScratchTree &tree) {
  return tree.Root() + '/' + std::to_string(::getpid());
}

void TestBindMakesTheSocketForItsOwnerAndGroupOnly(const ScratchTree &tree) {
  const mode_t before = ::umask(0);
  ::umask(before);
  const auto bound = BindReconnect(tree.Root(), ::getpid());
  Expect(bound.has_value());
  struct stat info {};
  Expect(::lstat(PathOf(tree).c_str(), &info) == 0);
  Expect(S_ISSOCK(info.st_mode));
  Expect((info.st_mode & 07777U) == 0660);
  // The umask is as it was.
  const mode_t after = ::umask(0);
  ::umask(after);
  Expect(after == before);
  Expect(ConnectWithLimit(PathOf(tree)).Valid());
}

void TestBindReplacesAStaleEntry(const ScratchTree &tree) {
  tree.File(std::to_string(::getpid()));
  const auto over_a_file = BindReconnect(tree.Root(), ::getpid());
  Expect(over_a_file.has_value());
  // A socket left by a worker that died, whose pid this one has.
  const auto over_a_socket = BindReconnect(tree.Root(), ::getpid());
  Expect(over_a_socket.has_value());
  Expect(ConnectWithLimit(PathOf(tree)).Valid());
}

void TestBindGivesTheErrnoWhenItCannotBind(const ScratchTree &tree) {
  const auto missing = BindReconnect(tree.Root() + "/none", ::getpid());
  Expect(!missing.has_value());
  Expect(!missing.has_value() && missing.error() == ENOENT);
  const auto long_folder =
      BindReconnect(tree.Root() + '/' + std::string(200, 'x'), ::getpid());
  Expect(!long_folder.has_value());
  Expect(!long_folder.has_value() && long_folder.error() == ENAMETOOLONG);
  // A folder of that name can't be removed as a stale entry.
  tree.Dir(std::to_string(::getpid()));
  const auto over_a_folder = BindReconnect(tree.Root(), ::getpid());
  Expect(!over_a_folder.has_value());
}

// The reconnect socket bound in the tree, and a client connected to it.
std::pair<UniqueFd, UniqueFd> BoundAndConnected(const ScratchTree &tree) {
  auto listener = BindReconnect(tree.Root(), ::getpid());
  Expect(listener.has_value());
  UniqueFd client = ConnectWithLimit(PathOf(tree));
  Expect(client.Valid());
  return {listener ? *std::move(listener) : UniqueFd(), std::move(client)};
}

void TestAcceptTakesAPeerWithTheDisplaysUid(const ScratchTree &tree) {
  const auto [listener, client] = BoundAndConnected(tree);
  const auto taken = AcceptCore(listener.Get(), ::getuid());
  Expect(taken.has_value() && taken->Valid());
}

void TestAcceptClosesAPeerWithAnotherUid(const ScratchTree &tree) {
  const auto [listener, client] = BoundAndConnected(tree);
  const auto refused = AcceptCore(listener.Get(), ::getuid() + 1);
  Expect(refused.has_value() && !refused->Valid());
  // The connection was closed, so the client reads its end.
  std::array<char, 8> byte{};
  Expect(::recv(client.Get(), byte.data(), byte.size(), 0) == 0);
}

void TestAcceptWithNoConnectionIsEmpty(const ScratchTree &tree) {
  const auto listener = BindReconnect(tree.Root(), ::getpid());
  Expect(listener.has_value());
  const auto none = AcceptCore(listener->Get(), ::getuid());
  Expect(none.has_value() && !none->Valid());
}

void TestAcceptOnANonListenerIsTheErrno(
    [[maybe_unused]] const ScratchTree &tree) {
  const auto bad = AcceptCore(-1, ::getuid());
  Expect(!bad.has_value());
  Expect(!bad.has_value() && bad.error() == EBADF);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestBindMakesTheSocketForItsOwnerAndGroupOnly,
       TestBindReplacesAStaleEntry, TestBindGivesTheErrnoWhenItCannotBind,
       TestAcceptTakesAPeerWithTheDisplaysUid,
       TestAcceptClosesAPeerWithAnotherUid, TestAcceptWithNoConnectionIsEmpty,
       TestAcceptOnANonListenerIsTheErrno});
  return check_status();
}
