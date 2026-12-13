// Covers: scene-workers R16, R17
//
// The app-facing socket: bound in place of whatever was there, with mode 0660
// whatever the umask, and each connection taken with its peer's uid and pid,
// or refused and closed unread when the uid is not `app`'s.
#include "sys/app_socket.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <iterator>
#include <optional>
#include <string>
#include <utility>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../../../../../tests/support/cxx/failed_with.h"
#include "../../../../../../tests/support/cxx/open_path.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "kit/unique_fd.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AcceptApp;
using solibre::display::AppConnection;
using solibre::display::BindAppSocket;
using solibre::kit::UniqueFd;
using solibre::testing::DescriptorFlags;
using solibre::testing::Expect;
using solibre::testing::FailedWith;
using solibre::testing::ScratchTree;

// A client's connection to the socket at `path`.
UniqueFd Connect(const std::string &path) {
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  std::ranges::copy(path, std::begin(address.sun_path));
  UniqueFd socket(::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0));
  // The system's socket calls take the generic address type.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto *generic = reinterpret_cast<const sockaddr *>(&address);
  Expect(::connect(socket.Get(), generic, sizeof(address)) == 0);
  return socket;
}

mode_t ModeOf(const std::string &path) {
  struct stat info {};
  Expect(::stat(path.c_str(), &info) == 0);
  return info.st_mode;
}

// The connection taken for the app's uid, if one was.
std::optional<AppConnection> Take(int listener, uid_t app_uid) {
  auto taken = AcceptApp(listener, app_uid);
  Expect(taken.has_value());
  if (!taken.has_value()) {
    return std::nullopt;
  }
  return *std::move(taken);
}

void TestTheSocketIsBoundWithModeZeroSixSixtyWhateverTheUmask(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const mode_t before = ::umask(0);
  static_cast<void>(::umask(022));
  const auto bound = BindAppSocket(path);
  const mode_t after = ::umask(before);
  Expect(bound.has_value());
  Expect(S_ISSOCK(ModeOf(path)));
  Expect((ModeOf(path) & 0777) == 0660);
  // The umask is the caller's again.
  Expect(after == 022);
}

void TestTheListenerIsCloseOnExecAndDoesNotWait(const ScratchTree &tree) {
  const auto listener = BindAppSocket(tree.Root() + "/socket");
  Expect(listener.has_value());
  Expect((DescriptorFlags(listener->Get()) & FD_CLOEXEC) != 0);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  Expect((::fcntl(listener->Get(), F_GETFL) & O_NONBLOCK) != 0);
}

void TestAStaleEntryIsReplaced(const ScratchTree &tree) {
  tree.File("socket");
  const auto first = BindAppSocket(tree.Root() + "/socket");
  Expect(first.has_value());
  Expect(S_ISSOCK(ModeOf(tree.Root() + "/socket")));
  // A socket left by an earlier core.
  const auto second = BindAppSocket(tree.Root() + "/socket");
  Expect(second.has_value());
  const UniqueFd client = Connect(tree.Root() + "/socket");
  Expect(Take(second->Get(), ::getuid()).has_value());
}

void TestAPathThatCannotBeBoundGivesItsErrno(const ScratchTree &tree) {
  Expect(FailedWith(BindAppSocket(tree.Root() + "/missing/socket"), ENOENT));
  Expect(FailedWith(BindAppSocket(tree.Root() + "/" + std::string(120, 'a')),
                    ENAMETOOLONG));
}

void TestAConnectionFromTheAppsUidIsTakenWithItsUidAndPid(
    const ScratchTree &tree) {
  const auto listener = BindAppSocket(tree.Root() + "/socket");
  Expect(listener.has_value());
  const UniqueFd client = Connect(tree.Root() + "/socket");
  const auto connection = Take(listener->Get(), ::getuid());
  Expect(connection.has_value());
  if (!connection.has_value()) {
    return;
  }
  Expect(connection->fd.Valid());
  Expect(connection->uid == ::getuid());
  Expect(connection->pid == ::getpid());
  Expect((DescriptorFlags(connection->fd.Get()) & FD_CLOEXEC) != 0);
}

void TestAConnectionFromAnotherUidIsClosedUnread(const ScratchTree &tree) {
  const auto listener = BindAppSocket(tree.Root() + "/socket");
  Expect(listener.has_value());
  const UniqueFd client = Connect(tree.Root() + "/socket");
  Expect(!Take(listener->Get(), ::getuid() + 1).has_value());
  // The client sees the end of the connection, not a refusal to connect.
  std::array<char, 1> byte{};
  Expect(::recv(client.Get(), byte.data(), 1, 0) == 0);
}

void TestNothingWaitingIsNothingTaken(const ScratchTree &tree) {
  const auto listener = BindAppSocket(tree.Root() + "/socket");
  Expect(listener.has_value());
  Expect(!Take(listener->Get(), ::getuid()).has_value());
}

void TestAListenerThatIsNotOneGivesTheErrno(const ScratchTree & /*tree*/) {
  Expect(FailedWith(AcceptApp(-1, 0), EBADF));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  solibre::testing::RunTreeCases(
      argc, argv,
      {TestTheSocketIsBoundWithModeZeroSixSixtyWhateverTheUmask,
       TestTheListenerIsCloseOnExecAndDoesNotWait, TestAStaleEntryIsReplaced,
       TestAPathThatCannotBeBoundGivesItsErrno,
       TestAConnectionFromTheAppsUidIsTakenWithItsUidAndPid,
       TestAConnectionFromAnotherUidIsClosedUnread,
       TestNothingWaitingIsNothingTaken,
       TestAListenerThatIsNotOneGivesTheErrno});
  return check_status();
}
