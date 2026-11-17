// Covers: scene-workers R49
//
// The test client's connection over real sockets: connecting to a socket
// that is there and one that isn't, sending to a worker that reads and one
// that has gone, and the messages that arrive.
#include "sys/connection.h"

#include <sys/socket.h>
#include <sys/un.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../expect.h"
#include "../../scratch_tree.h"
#include "../../syscall_faults.h"
#include "protocol/app.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"

// The sizes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::ConnectTo;
using solibre::display::NextMessage;
using solibre::display::Outgoing;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::SendPacket;
using solibre::display::UniqueFd;
using solibre::display::testing::Call;
using solibre::display::testing::Expect;
using solibre::display::testing::SyscallFaults;
namespace app = solibre::display::protocol::app;

struct Pair {
  UniqueFd mine;
  UniqueFd peer;
};

Pair MakePair() {
  std::array<int, 2> fds{};
  Expect(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, fds.data()) ==
         0);
  return {UniqueFd(fds[0]), UniqueFd(fds[1])};
}

Outgoing Encoded(const app::Close &message) {
  auto packet = Encode(message);
  Expect(packet.has_value());
  return packet ? *std::move(packet) : Outgoing{};
}

void TestAMessageOfTheWorkerIsDecodedAndANonMessageIsAProblem() {
  const Pair pair = MakePair();
  Expect(SendPacket(pair.peer.Get(), Encoded(app::Close{4})));
  const auto message = NextMessage(pair.mine.Get());
  Expect(message.has_value());
  if (message) {
    const std::optional<app::FromWorker> &first = message.value();
    Expect(first.has_value() && std::holds_alternative<app::Close>(*first));
  }
  Outgoing garbage;
  garbage.bytes.assign(1, static_cast<std::byte>(0xFF));
  Expect(SendPacket(pair.peer.Get(), garbage));
  const auto bad = NextMessage(pair.mine.Get());
  Expect(!bad.has_value());
}

// Whether the next message is the worker's `close` of 4 after the calls that
// the script gives results for, and how many times the wait was made.
bool MessageAfter(
    Call call, const std::vector<solibre::display::testing::FaultStep> &steps,
    int *calls = nullptr) {
  const Pair pair = MakePair();
  Expect(SendPacket(pair.peer.Get(), Encoded(app::Close{4})));
  SyscallFaults::Script(call, pair.mine.Get(), steps);
  const auto message = NextMessage(pair.mine.Get());
  if (calls != nullptr) {
    *calls = SyscallFaults::Calls(call);
  }
  if (!message) {
    return false;
  }
  const std::optional<app::FromWorker> &first = message.value();
  return first.has_value() && std::holds_alternative<app::Close>(*first);
}

void TestAReceiveThatIsInterruptedOrFindsNothingIsMadeAgain() {
  Expect(MessageAfter(Call::kRecvmsg, {{-1, EINTR}}));
  Expect(MessageAfter(Call::kRecvmsg, {{-1, EAGAIN}}));
  Expect(MessageAfter(Call::kRecvmsg, {{-1, EINTR}, {-1, EAGAIN}}));
}

void TestAReceiveThatFailsIsTheEndOfTheConnection() {
  const Pair pair = MakePair();
  Expect(SendPacket(pair.peer.Get(), Encoded(app::Close{4})));
  SyscallFaults::Script(Call::kRecvmsg, pair.mine.Get(), {{-1, ECONNRESET}});
  const auto ended = NextMessage(pair.mine.Get());
  Expect(ended.has_value() && !ended->has_value());
}

void TestAWaitThatIsInterruptedIsMadeAgain() {
  int plain = 0;
  int interrupted = 0;
  Expect(MessageAfter(Call::kPoll, {}, &plain));
  Expect(MessageAfter(Call::kPoll, {{-1, EINTR}}, &interrupted));
  Expect(interrupted == plain + 1);
}

void TestAConnectionThatEndedIsNoMessage() {
  Pair pair = MakePair();
  pair.peer.Reset();
  const auto ended = NextMessage(pair.mine.Get());
  Expect(ended.has_value() && !ended->has_value());
}

void TestASendToAWorkerThatHasGoneIsFalse() {
  Pair pair = MakePair();
  pair.peer.Reset();
  Expect(!SendPacket(pair.mine.Get(), Encoded(app::Close{1})));
}

void TestASendToAFullQueueWaitsUntilTheWorkerReads() {
  const Pair pair = MakePair();
  const int small = 4096;
  ::setsockopt(pair.mine.Get(), SOL_SOCKET, SO_SNDBUF, &small, sizeof small);
  int queued = 0;
  while (solibre::display::Send(pair.mine.Get(), Encoded(app::Close{1}))) {
    ++queued;
  }
  const int peer = pair.peer.Get();
  std::thread reader([peer, queued] {
    for (int i = 0; i <= queued; ++i) {
      auto received = solibre::display::Receive(peer, 4096);
      Expect(received.has_value());
    }
  });
  Expect(SendPacket(pair.mine.Get(), Encoded(app::Close{2})));
  reader.join();
}

// A socket listening at the path.
UniqueFd Listening(const std::string &path) {
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  std::ranges::copy(path, std::span<char>(address.sun_path).begin());
  UniqueFd socket(::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0));
  // bind takes the generic address type.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto *generic = reinterpret_cast<const sockaddr *>(&address);
  Expect(::bind(socket.Get(), generic, sizeof address) == 0);
  Expect(::listen(socket.Get(), 1) == 0);
  return socket;
}

void TestConnectingToASocketThatIsThere(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const UniqueFd listener = Listening(path);
  const auto client = ConnectTo(path);
  Expect(client.has_value() && client->Valid());
}

void TestConnectingToNoSocketOrAPathTooLongIsTheErrno(const ScratchTree &tree) {
  const auto missing = ConnectTo(tree.Root() + "/none");
  Expect(!missing.has_value() && missing.error() == ENOENT);
  const auto long_path = ConnectTo(std::string(200, 'x'));
  Expect(!long_path.has_value() && long_path.error() == ENAMETOOLONG);
  // The name and its end fit the address: the longest that does is not too
  // long, and one more character is.
  const std::size_t room = sizeof(sockaddr_un::sun_path);
  const auto longest = ConnectTo(std::string(room - 1, 'x'));
  Expect(!longest.has_value() && longest.error() == ENOENT);
  const auto one_over = ConnectTo(std::string(room, 'x'));
  Expect(!one_over.has_value() && one_over.error() == ENAMETOOLONG);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main(int argc, char **argv) {
  TestAMessageOfTheWorkerIsDecodedAndANonMessageIsAProblem();
  TestAReceiveThatIsInterruptedOrFindsNothingIsMadeAgain();
  TestAReceiveThatFailsIsTheEndOfTheConnection();
  TestAWaitThatIsInterruptedIsMadeAgain();
  TestAConnectionThatEndedIsNoMessage();
  TestASendToAWorkerThatHasGoneIsFalse();
  TestASendToAFullQueueWaitsUntilTheWorkerReads();
  RunTreeCases(argc, argv,
               {TestConnectingToASocketThatIsThere,
                TestConnectingToNoSocketOrAPathTooLongIsTheErrno});
  return check_status();
}
