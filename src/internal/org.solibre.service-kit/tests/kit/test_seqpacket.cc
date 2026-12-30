// Covers: display-core R3, R6, R7; config-service R42, R45, R46
//
// The kit's sockets over real sockets in the test's scratch folder: bound
// with its mode and group, listening, accepted with the peer's uid, messages
// read with every received descriptor closed, and sent with a descriptor.
#include "kit/seqpacket.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/failed_with.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "../../../../../tests/support/cxx/socket_client.h"
#include "../../../../../tests/support/cxx/socket_io.h"
#include "kit/unique_fd.h"

// The values below are the spec's own: the socket's mode and the protocol's
// sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::kit::Accept;
using solibre::kit::Bind;
using solibre::kit::Connect;
using solibre::kit::Listen;
using solibre::kit::Receive;
using solibre::kit::Send;
using solibre::kit::UniqueFd;
using solibre::testing::ConnectTo;
using solibre::testing::FailedWith;
using solibre::testing::MakePipe;
using solibre::testing::ReceiveReply;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;
using solibre::testing::SendWith;

// The most bytes a message may have in these cases.
constexpr std::size_t kMaxMessage = 512;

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
  Pair pair{.listener = std::move(*bound), .client = ConnectTo(path)};
  CHECK(pair.client.Valid());
  return pair;
}

std::vector<std::byte> Bytes(std::size_t count, std::byte fill) {
  std::vector<std::byte> bytes(count, fill);
  return bytes;
}

// The connection that the listener has waiting, or nothing after a check
// that fails.
std::optional<solibre::kit::Accepted> AcceptOne(const Pair &pair) {
  auto accepted = Accept(pair.listener.Get());
  CHECK(accepted.has_value());
  if (!accepted) {
    return std::nullopt;
  }
  return std::move(*accepted);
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

void ExpectReceived(const std::expected<solibre::kit::Incoming, int> &message,
                    const std::vector<std::byte> &sent,
                    bool truncated = false) {
  CHECK(message.has_value());
  if (message) {
    CHECK(message->bytes == sent);
    CHECK(message->truncated == truncated);
    CHECK(!message->had_control);
    CHECK(!message->closed);
  }
}

void TestReceiveReadsOneMessage(const ScratchTree &tree) {
  const Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  const auto sent = Bytes(264, std::byte{7});
  CHECK(SendWith(pair.client.Get(), sent, {}) == 264);
  ExpectReceived(Receive(accepted->fd.Get(), kMaxMessage), sent);
}

void TestReceiveCutsAndMarksALongMessage(const ScratchTree &tree) {
  const Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  CHECK(SendWith(pair.client.Get(), Bytes(kMaxMessage + 100, std::byte{1}),
                 {}) > 0);
  const auto message = Receive(accepted->fd.Get(), kMaxMessage);
  CHECK(message.has_value());
  if (message) {
    CHECK(message->bytes.size() == kMaxMessage);
    CHECK(message->truncated);
  }
}

void TestReceiveSaysWhenThePeerClosed(const ScratchTree &tree) {
  Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  pair.client.Reset();
  const auto message = Receive(accepted->fd.Get(), kMaxMessage);
  CHECK(message.has_value());
  if (message) {
    CHECK(message->closed);
    CHECK(message->bytes.empty());
  }
}

// The pipe's read end shows end-of-file when nothing holds its write end.
bool WriteEndIsGone(const solibre::testing::Pipe &pipe) {
  std::array<char, 1> byte{};
  return ::read(pipe.read_end.Get(), byte.data(), byte.size()) == 0;
}

// Sends a message that carries `copies` descriptors of one pipe's write end,
// receives it, and checks that it is marked as carrying control data and that
// every copy was closed.
void ExpectEveryCopyClosed(const ScratchTree &tree, std::size_t copies) {
  const Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  solibre::testing::Pipe pipe = MakePipe();
  const std::vector<int> descriptors(copies, pipe.write_end.Get());
  CHECK(SendWith(pair.client.Get(), Bytes(8, std::byte{2}), descriptors) == 8);
  pipe.write_end.Reset();
  const auto message = Receive(accepted->fd.Get(), kMaxMessage);
  CHECK(message.has_value());
  if (message) {
    CHECK(message->had_control);
  }
  CHECK(WriteEndIsGone(pipe));
}

void TestReceiveClosesADescriptorItCarries(const ScratchTree &tree) {
  ExpectEveryCopyClosed(tree, 1);
}

void TestReceiveClosesEveryDescriptorEvenWhenThereAreTooManyToHold(
    const ScratchTree &tree) {
  ExpectEveryCopyClosed(tree, 100);
}

void TestSendDeliversTheBytesAndTheDescriptor(const ScratchTree &tree) {
  const Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  const solibre::testing::Pipe pipe = MakePipe();
  const auto bytes = Bytes(8, std::byte{9});
  CHECK(Send(accepted->fd.Get(), bytes, pipe.write_end.Get()).has_value());
  const auto reply = ReceiveReply(pair.client.Get());
  CHECK(reply.bytes == bytes);
  CHECK(reply.descriptor.has_value());
  if (reply.descriptor) {
    const UniqueFd received(*reply.descriptor);
    const std::array<char, 1> byte{'x'};
    CHECK(::write(received.Get(), byte.data(), byte.size()) == 1);
    std::array<char, 1> back{};
    CHECK(::read(pipe.read_end.Get(), back.data(), back.size()) == 1);
  }
}

void TestSendWithoutADescriptorSendsOnlyBytes(const ScratchTree &tree) {
  const Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  CHECK(Send(accepted->fd.Get(), Bytes(8, std::byte{3}), std::nullopt)
            .has_value());
  const auto reply = ReceiveReply(pair.client.Get());
  CHECK(reply.bytes.size() == 8);
  CHECK(!reply.descriptor.has_value());
}

void TestSendToAClosedPeerFailsAndRaisesNoSignal(const ScratchTree &tree) {
  Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  pair.client.Reset();
  const auto result =
      Send(accepted->fd.Get(), Bytes(8, std::byte{3}), std::nullopt);
  CHECK(!result.has_value());
  if (!result) {
    CHECK(result.error() == EPIPE);
  }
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

void TestReceiveClosesNoDescriptorButTheOnesItCarries(const ScratchTree &tree) {
  const Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  // Descriptor 0 holds a pipe's write end for the call: a receive that closes
  // more than it was sent would take it.
  solibre::testing::Pipe held = MakePipe();
  const int saved = ::dup(0);
  CHECK(saved >= 0);
  CHECK(::dup2(held.write_end.Get(), 0) == 0);
  held.write_end.Reset();
  const solibre::testing::Pipe carried = MakePipe();
  CHECK(SendWith(pair.client.Get(), Bytes(8, std::byte{2}),
                 {carried.write_end.Get()}) == 8);
  const auto message = Receive(accepted->fd.Get(), kMaxMessage);
  std::array<char, 1> byte{};
  const bool still_held =
      ::read(held.read_end.Get(), byte.data(), byte.size()) == -1 &&
      errno == EAGAIN;
  CHECK(::dup2(saved, 0) == 0);
  ::close(saved);
  CHECK(message.has_value());
  CHECK(still_held);
}

// The interrupted-call retry runs only for a call that failed with EINTR, not
// for a stale errno left by an earlier failure.
void TestReceiveAndSendIgnoreAStaleInterruptedErrno(const ScratchTree &tree) {
  Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  const auto sent = Bytes(8, std::byte{4});
  CHECK(SendWith(pair.client.Get(), sent, {}) == 8);
  errno = EINTR;
  ExpectReceived(Receive(accepted->fd.Get(), kMaxMessage), sent);
  errno = EINTR;
  CHECK(Send(accepted->fd.Get(), sent, std::nullopt).has_value());
  CHECK(ReceiveReply(pair.client.Get()).bytes == sent);
  pair.client.Reset();
  errno = EINTR;
  const auto ended = Receive(accepted->fd.Get(), kMaxMessage);
  CHECK(ended.has_value());
  if (ended) {
    CHECK(ended->closed);
  }
}

void TestSendOfNothingSucceeds(const ScratchTree &tree) {
  const Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  CHECK(Send(accepted->fd.Get(), {}, std::nullopt).has_value());
}

// A peer that never reads must not hold the sender: once the socket's buffer
// is full, Send gives EAGAIN at once instead of waiting.
void TestSendNeverWaitsForAPeerThatDoesNotRead(const ScratchTree &tree) {
  const Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  constexpr int kMostMessages = 100000;
  constexpr auto kPatience = std::chrono::seconds(1);
  const timeval limit{.tv_sec = 3, .tv_usec = 0};
  // SOL_SOCKET and SO_SNDTIMEO come from the headers behind <sys/socket.h>.
  // NOLINTNEXTLINE(misc-include-cleaner)
  ::setsockopt(accepted->fd.Get(), SOL_SOCKET, SO_SNDTIMEO, &limit,
               sizeof limit);
  const auto start = std::chrono::steady_clock::now();
  std::optional<int> error;
  for (int sent = 0; sent < kMostMessages && !error; ++sent) {
    const auto result =
        Send(accepted->fd.Get(), Bytes(8, std::byte{5}), std::nullopt);
    if (!result) {
      error = result.error();
    }
  }
  CHECK(error == EAGAIN);
  CHECK(std::chrono::steady_clock::now() - start < kPatience);
}

// The socket's place in the tree.
std::string SocketPath(const ScratchTree &tree) {
  return tree.Root() + "/socket";
}

// A listening socket in the tree, or an invalid descriptor after a check that
// fails.
UniqueFd Listener(const ScratchTree &tree) {
  auto bound = Bind(SocketPath(tree), 0660, ::getgid());
  CHECK(bound.has_value());
  if (!bound) {
    return {};
  }
  CHECK(Listen(bound->Get()).has_value());
  return std::move(*bound);
}

void TestReceiveCutsAMessageLongerThanTheMostAskedFor(const ScratchTree &tree) {
  const Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  CHECK(SendWith(pair.client.Get(), Bytes(20, std::byte{6}), {}) == 20);
  ExpectReceived(Receive(accepted->fd.Get(), 8), Bytes(8, std::byte{6}), true);
}

void TestReceiveDoesNotCutAMessageThatFitsExactly(const ScratchTree &tree) {
  const Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  CHECK(SendWith(pair.client.Get(), Bytes(8, std::byte{7}), {}) == 8);
  ExpectReceived(Receive(accepted->fd.Get(), 8), Bytes(8, std::byte{7}));
}

void TestReceiveToldAMessageOfNoBytesFromAHangUp(const ScratchTree &tree) {
  Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  CHECK(SendWith(pair.client.Get(), {}, {}) == 0);
  ExpectReceived(Receive(accepted->fd.Get(), kMaxMessage), {});
  pair.client.Reset();
  const auto ended = Receive(accepted->fd.Get(), kMaxMessage);
  CHECK(ended.has_value());
  if (ended) {
    CHECK(ended->closed);
  }
}

void TestConnectGivesAConnectionTheListenerAccepts(const ScratchTree &tree) {
  const UniqueFd listener = Listener(tree);
  const auto connected = Connect(SocketPath(tree));
  CHECK(connected.has_value());
  const auto accepted = Accept(listener.Get());
  CHECK(accepted.has_value());
  if (accepted) {
    CHECK(accepted->uid == ::getuid());
  }
}

void TestAConnectedSocketNeitherReadsNorWritesWaiting(const ScratchTree &tree) {
  const UniqueFd listener = Listener(tree);
  const auto connected = Connect(SocketPath(tree));
  CHECK(connected.has_value());
  if (!connected) {
    return;
  }
  // A read with nothing waiting gives EAGAIN at once: the socket does not
  // wait.
  CHECK(FailedWith(Receive(connected->Get(), kMaxMessage), EAGAIN));
  CHECK(
      Send(connected->Get(), Bytes(4, std::byte{1}), std::nullopt).has_value());
}

void TestAListenerTakesAsManyWaitingConnectionsAsItsBacklog(
    const ScratchTree &tree) {
  auto bound = Bind(SocketPath(tree), 0660, ::getgid());
  CHECK(bound.has_value());
  if (!bound) {
    return;
  }
  CHECK(Listen(bound->Get(), 16).has_value());
  std::vector<UniqueFd> waiting;
  for (int count = 0; count < 16; ++count) {
    auto connected = Connect(SocketPath(tree));
    CHECK(connected.has_value());
    if (connected) {
      waiting.push_back(std::move(*connected));
    }
  }
  CHECK(waiting.size() == 16);
}

void TestConnectGivesTheErrnoWhenNobodyListens(const ScratchTree &tree) {
  const std::string path = SocketPath(tree);
  CHECK(FailedWith(Connect(path), ENOENT));
  const auto bound = Bind(path, 0660, ::getgid());
  CHECK(bound.has_value());
  CHECK(FailedWith(Connect(path), ECONNREFUSED));
  tree.File("plain");
  CHECK(FailedWith(Connect(tree.Root() + "/plain"), ECONNREFUSED));
}

void TestConnectRefusesAPathThatDoesNotFitASocketAddress(
    const ScratchTree &tree) {
  CHECK(FailedWith(Connect(PathOfLength(tree, kLongestSocketPath)), ENOENT));
  CHECK(FailedWith(Connect(PathOfLength(tree, kLongestSocketPath + 1)),
                   ENAMETOOLONG));
}

void TestConnectGivesEagainWhenTheListenersBacklogIsFull(
    const ScratchTree &tree) {
  const UniqueFd listener = Listener(tree);
  constexpr int kMostConnections = 16;
  std::vector<UniqueFd> kept;
  std::optional<int> error;
  for (int count = 0; count < kMostConnections && !error; ++count) {
    auto connected = Connect(SocketPath(tree));
    if (connected) {
      kept.push_back(std::move(*connected));
    } else {
      error = connected.error();
    }
  }
  CHECK(error == EAGAIN);
}

void TestAnAcceptedConnectionNeverWaitsForAMessage(const ScratchTree &tree) {
  const Pair pair = Connected(tree);
  auto accepted = AcceptOne(pair);
  if (!accepted) {
    return;
  }
  // Nothing was sent: a blocking socket would wait here for ever.
  CHECK(FailedWith(Receive(accepted->fd.Get(), kMaxMessage), EAGAIN));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestAnAcceptedConnectionNeverWaitsForAMessage,
                TestBindMakesTheSocketWithItsModeAndGroup,
                TestBindRefusesAPathThatCannotBeBound,
                TestBindRefusesAPathThatHoldsSomething,
                TestAcceptGivesThePeersUid,
                TestListenFailsOnASocketThatIsNoListener,
                TestReceiveReadsOneMessage,
                TestReceiveCutsAndMarksALongMessage,
                TestReceiveSaysWhenThePeerClosed,
                TestReceiveClosesADescriptorItCarries,
                TestReceiveClosesEveryDescriptorEvenWhenThereAreTooManyToHold,
                TestSendDeliversTheBytesAndTheDescriptor,
                TestSendWithoutADescriptorSendsOnlyBytes,
                TestSendToAClosedPeerFailsAndRaisesNoSignal,
                TestBindTakesAPathOfTheLongestLengthAndRefusesOneByteMore,
                TestReceiveClosesNoDescriptorButTheOnesItCarries,
                TestReceiveAndSendIgnoreAStaleInterruptedErrno,
                TestSendOfNothingSucceeds,
                TestSendNeverWaitsForAPeerThatDoesNotRead,
                TestReceiveCutsAMessageLongerThanTheMostAskedFor,
                TestReceiveDoesNotCutAMessageThatFitsExactly,
                TestReceiveToldAMessageOfNoBytesFromAHangUp,
                TestConnectGivesAConnectionTheListenerAccepts,
                TestAConnectedSocketNeitherReadsNorWritesWaiting,
                TestAListenerTakesAsManyWaitingConnectionsAsItsBacklog,
                TestConnectGivesTheErrnoWhenNobodyListens,
                TestConnectRefusesAPathThatDoesNotFitASocketAddress,
                TestConnectGivesEagainWhenTheListenersBacklogIsFull});
  return check_status();
}
