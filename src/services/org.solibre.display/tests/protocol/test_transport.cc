// Covers: scene-workers R6, R16, R33, R49
//
// The shared packet transport over real socket pairs: one packet with its
// descriptors, a closed peer, truncation, stray control data, a full queue and
// the descriptors a packet leaves closed; and the sockets it makes: an
// address, a connection, a listening socket and the peer it accepts.
#include "shared/transport.h"

// jscpd:ignore-start (the kit's test_seqpacket includes the same headers)
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
// jscpd:ignore-end

#include <array>
#include <cerrno>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "kit/unique_fd.h"
#include "packet_ends.h"

// The values below are test data: byte counts and descriptor counts, and the
// socket constants come from headers the checks don't see them in.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::AcceptPeer;
using solibre::display::BindAt;
using solibre::display::ConnectTo;
using solibre::display::Incoming;
using solibre::display::ListenAt;
using solibre::display::Outgoing;
using solibre::display::Peer;
using solibre::display::Receive;
using solibre::display::Send;
using solibre::display::testing::MakePacketEnds;
using solibre::display::testing::TakePacket;
using solibre::kit::UniqueFd;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

constexpr std::size_t kMax = 64;
constexpr std::size_t kMostDescriptors = 5;

using Pair = solibre::display::testing::PacketEnds;

Pair MakePipe() {
  std::array<int, 2> fds{};
  CHECK(::pipe(fds.data()) == 0);
  return {.left = UniqueFd(fds[0]), .right = UniqueFd(fds[1])};
}

std::vector<std::byte> Bytes(std::size_t count) {
  std::vector<std::byte> bytes(count);
  for (std::size_t i = 0; i < count; ++i) {
    bytes[i] = static_cast<std::byte>(i + 1);
  }
  return bytes;
}

int FdFlags(int fd) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::fcntl(fd, F_GETFD);
}

bool IsOpen(int fd) { return FdFlags(fd) >= 0; }

// Takes the packet that is waiting.
Incoming Take(int fd) { return TakePacket(fd, kMax); }

void SendPacket(const Pair &pair, std::size_t bytes, std::vector<int> fds) {
  const auto sent = Send(
      pair.left.Get(), Outgoing{.bytes = Bytes(bytes), .fds = std::move(fds)});
  CHECK(sent.has_value());
}

void TestAPacketArrivesWithItsBytes() {
  const Pair pair = MakePacketEnds();
  SendPacket(pair, 5, {});

  const Incoming incoming = Take(pair.right.Get());

  CHECK(incoming.bytes == Bytes(5));
  CHECK(incoming.fds.empty());
  CHECK(!incoming.truncated);
  CHECK(!incoming.other_control);
}

// A packet of two bytes that came with the read ends of two pipes.
struct TwoPipesSent {
  Pair first = MakePipe();
  Pair second = MakePipe();
  Incoming incoming;
};

TwoPipesSent SendTwoPipes() {
  TwoPipesSent sent;
  const Pair pair = MakePacketEnds();
  SendPacket(pair, 2, {sent.first.left.Get(), sent.second.left.Get()});
  sent.incoming = Take(pair.right.Get());
  return sent;
}

void TestDescriptorsArriveCloseOnExec() {
  const TwoPipesSent sent = SendTwoPipes();
  const auto &fds = sent.incoming.fds;
  CHECK(fds.size() == 2);
  if (fds.size() == 2) {
    CHECK((FdFlags(fds[0].Get()) & FD_CLOEXEC) != 0);
    CHECK((FdFlags(fds[1].Get()) & FD_CLOEXEC) != 0);
  }
}

void TestDescriptorsArriveInTheOrderSent() {
  const TwoPipesSent sent = SendTwoPipes();
  const Pair &first = sent.first;
  const Pair &second = sent.second;
  const Incoming &incoming = sent.incoming;

  CHECK(incoming.fds.size() == 2);
  if (incoming.fds.size() != 2) {
    return;
  }
  // Each is a duplicate of its pipe's read end: a byte written to the pipe
  // comes out of the descriptor, and a byte can't cross to the other.
  CHECK(::write(first.right.Get(), "a", 1) == 1);
  CHECK(::write(second.right.Get(), "b", 1) == 1);
  std::array<char, 1> got{};
  CHECK(::read(incoming.fds[0].Get(), got.data(), 1) == 1);
  CHECK(got[0] == 'a');
  CHECK(::read(incoming.fds[1].Get(), got.data(), 1) == 1);
  CHECK(got[0] == 'b');
}

void TestSendBorrowsTheDescriptors() {
  const Pair pair = MakePacketEnds();
  const Pair pipe = MakePipe();

  SendPacket(pair, 1, {pipe.left.Get()});

  CHECK(IsOpen(pipe.left.Get()));
}

void TestAClosedPeerIsAnEmptyOptional() {
  Pair pair = MakePacketEnds();
  pair.left.Reset();

  const auto received = Receive(pair.right.Get(), kMax);

  CHECK(received.has_value());
  if (received.has_value()) {
    CHECK(!received->has_value());
  }
}

void TestAnEmptyQueueGivesEagain() {
  const Pair pair = MakePacketEnds();

  const auto received = Receive(pair.right.Get(), kMax);

  CHECK(!received.has_value());
  if (!received.has_value()) {
    CHECK(received.error() == EAGAIN);
  }
}

// The flags are `recvmsg`'s own: `MSG_DONTWAIT` on a blocking socket with
// nothing queued gives `EAGAIN` where it would otherwise wait.
void TestReceiveFlagsGoToTheSystem() {
  std::array<int, 2> fds{};
  CHECK(::socketpair(AF_UNIX, SOCK_SEQPACKET, 0, fds.data()) == 0);
  const UniqueFd left(fds[0]);
  const UniqueFd right(fds[1]);

  const auto received = Receive(right.Get(), kMax, MSG_DONTWAIT);

  CHECK(!received.has_value());
  if (!received.has_value()) {
    CHECK(received.error() == EAGAIN);
  }
}

void TestAPacketOverTheLimitIsTruncated() {
  const Pair pair = MakePacketEnds();
  SendPacket(pair, kMax + 10, {});

  const Incoming incoming = Take(pair.right.Get());

  CHECK(incoming.truncated);
  CHECK(incoming.bytes.size() == kMax);
}

void TestAPacketOfExactlyTheLimitIsNotTruncated() {
  const Pair pair = MakePacketEnds();
  SendPacket(pair, kMax, {});

  const Incoming incoming = Take(pair.right.Get());

  CHECK(!incoming.truncated);
  CHECK(incoming.bytes.size() == kMax);
}

// Sends one packet carrying `count` descriptors.
Incoming TakeWithDescriptors(std::size_t count) {
  const Pair pair = MakePacketEnds();
  std::vector<Pair> pipes;
  std::vector<int> fds;
  for (std::size_t i = 0; i < count; ++i) {
    pipes.push_back(MakePipe());
    fds.push_back(pipes.back().left.Get());
  }
  SendPacket(pair, 1, fds);
  return Take(pair.right.Get());
}

void TestFiveDescriptorsArrive() {
  const Incoming incoming = TakeWithDescriptors(kMostDescriptors);

  CHECK(incoming.fds.size() == kMostDescriptors);
  CHECK(!incoming.truncated);
}

void TestASixthDescriptorTruncatesThePacket() {
  const Incoming incoming = TakeWithDescriptors(kMostDescriptors + 1);

  CHECK(incoming.truncated);
  CHECK(incoming.fds.size() == kMostDescriptors);
}

void TestStrayControlDataIsReported() {
  const Pair pair = MakePacketEnds();
  const int on = 1;
  CHECK(::setsockopt(pair.right.Get(), SOL_SOCKET, SO_PASSCRED, &on,
                     sizeof(on)) == 0);
  SendPacket(pair, 3, {});

  const Incoming incoming = Take(pair.right.Get());

  CHECK(incoming.other_control);
  CHECK(incoming.fds.empty());
}

void TestDroppedDescriptorsAreClosed() {
  const Pair pair = MakePacketEnds();
  const Pair pipe = MakePipe();
  SendPacket(pair, 1, {pipe.left.Get()});
  int received_fd = -1;
  {
    const Incoming incoming = Take(pair.right.Get());
    CHECK(incoming.fds.size() == 1);
    if (incoming.fds.size() != 1) {
      return;
    }
    received_fd = incoming.fds[0].Get();
    CHECK(IsOpen(received_fd));
  }

  CHECK(!IsOpen(received_fd));
}

void TestAFullQueueGivesEagainToTheCaller() {
  const Pair pair = MakePacketEnds();
  const int small = 4096;
  CHECK(::setsockopt(pair.left.Get(), SOL_SOCKET, SO_SNDBUF, &small,
                     sizeof(small)) == 0);
  std::optional<int> error;
  for (int i = 0; i < 100000 && !error.has_value(); ++i) {
    const auto sent =
        Send(pair.left.Get(), Outgoing{.bytes = Bytes(kMax), .fds = {}});
    if (!sent.has_value()) {
      error = sent.error();
    }
  }

  CHECK(error.has_value());
  CHECK(error.value_or(0) == EAGAIN);
}

void TestSendingToAClosedPeerIsAnErrorNotASignal() {
  Pair pair = MakePacketEnds();
  pair.right.Reset();

  const auto sent =
      Send(pair.left.Get(), Outgoing{.bytes = Bytes(1), .fds = {}});

  CHECK(!sent.has_value());
  if (!sent.has_value()) {
    CHECK(sent.error() == EPIPE);
  }
}

// What `ListenAt` lets the file's mode be: the socket's 0777 less the umask.
constexpr mode_t kOnlyOwnerAndGroup = 0660;
constexpr mode_t kUmaskGivingThat = 0117;

mode_t ModeOf(const std::string &path) {
  struct stat info {};
  CHECK(::stat(path.c_str(), &info) == 0);
  return info.st_mode;
}

mode_t CurrentUmask() {
  const mode_t current = ::umask(0);
  ::umask(current);
  return current;
}

// Whether the result is the errno given.
template <typename Value>
bool FailsWith(const std::expected<Value, int> &result, int error) {
  return !result && result.error() == error;
}

// The connection a taken result holds; nothing when it holds none.
const Peer *Taken(const std::expected<std::optional<Peer>, int> &result) {
  if (!result) {
    return nullptr;
  }
  const std::optional<Peer> &peer = *result;
  return peer.has_value() ? &*peer : nullptr;
}

// A listening socket in the tree, and a client connected to it.
struct Meeting {
  UniqueFd listener;
  UniqueFd client;
};

Meeting MeetAt(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  auto listener = ListenAt(path, 0, 1);
  CHECK(listener.has_value());
  auto client = ConnectTo(path);
  CHECK(client.has_value());
  return {.listener = listener ? *std::move(listener) : UniqueFd(),
          .client = client ? *std::move(client) : UniqueFd()};
}

// Whether the descriptor does not wait.
bool IsNonBlocking(int fd) {
  // fcntl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return (::fcntl(fd, F_GETFL) & O_NONBLOCK) != 0;
}

void TestABoundSocketIsAtItsPathAndWaitsOnlyWhenAsked(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const auto bound = BindAt(path, false);
  CHECK(bound.has_value());
  CHECK(S_ISSOCK(ModeOf(path)));
  CHECK(!IsNonBlocking(bound->Get()));
  CHECK((FdFlags(bound->Get()) & FD_CLOEXEC) != 0);
  const auto not_waiting = BindAt(tree.Root() + "/other", true);
  CHECK(not_waiting.has_value());
  CHECK(IsNonBlocking(not_waiting->Get()));
}

void TestBindingNeedsAPathThatFitsAndHoldsNothing(const ScratchTree &tree) {
  // The longest path that fits is not too long, and one more character is.
  const std::size_t room = sizeof(sockaddr_un::sun_path);
  std::string path = tree.Root() + "/none/";
  path.append(room - 1 - path.size(), 'x');
  CHECK(FailsWith(BindAt(path, false), ENOENT));
  path.push_back('x');
  CHECK(FailsWith(BindAt(path, false), ENAMETOOLONG));
  tree.File("plain");
  CHECK(FailsWith(BindAt(tree.Root() + "/plain", false), EADDRINUSE));
}

void TestAListeningSocketIsMadeUnderTheUmaskAndItIsRestored(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const mode_t before = CurrentUmask();
  const auto listener = ListenAt(path, kUmaskGivingThat, 2);
  CHECK(listener.has_value());
  CHECK(CurrentUmask() == before);
  CHECK(S_ISSOCK(ModeOf(path)));
  CHECK((ModeOf(path) & 0777) == kOnlyOwnerAndGroup);
}

void TestAListeningSocketIsNonBlockingCloseOnExecAndListens(
    const ScratchTree &tree) {
  const Meeting meeting = MeetAt(tree);
  CHECK((FdFlags(meeting.listener.Get()) & FD_CLOEXEC) != 0);
  CHECK(Taken(AcceptPeer(meeting.listener.Get())) != nullptr);
  // Nothing waits now, and the socket does not wait for it.
  const auto none = AcceptPeer(meeting.listener.Get());
  CHECK(none.has_value());
  CHECK(Taken(none) == nullptr);
}

void TestAListeningSocketReplacesWhatWasThere(const ScratchTree &tree) {
  tree.File("socket");
  const std::string path = tree.Root() + "/socket";
  CHECK(ListenAt(path, kUmaskGivingThat, 1).has_value());
  CHECK(S_ISSOCK(ModeOf(path)));
  // A second one in its place: the first's file is replaced.
  CHECK(ListenAt(path, kUmaskGivingThat, 1).has_value());
}

void TestAListeningSocketFailsWithTheErrno(const ScratchTree &tree) {
  const mode_t before = CurrentUmask();
  CHECK(FailsWith(ListenAt(tree.Root() + "/none/socket", 0, 1), ENOENT));
  tree.Dir("folder");
  CHECK(FailsWith(ListenAt(tree.Root() + "/folder", 0, 1), EISDIR));
  const std::string long_path = tree.Root() + "/" + std::string(200, 'x');
  CHECK(FailsWith(ListenAt(long_path, 0, 1), ENAMETOOLONG));
  CHECK(CurrentUmask() == before);
}

void TestConnectingNeedsASocketThatIsThere(const ScratchTree &tree) {
  CHECK(FailsWith(ConnectTo(tree.Root() + "/none"), ENOENT));
  CHECK(FailsWith(ConnectTo(std::string(200, 'x')), ENAMETOOLONG));
  tree.File("plain");
  CHECK(FailsWith(ConnectTo(tree.Root() + "/plain"), ECONNREFUSED));
}

void TestAConnectionWaitsOnlyWhenAsked(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const auto listener = ListenAt(path, 0, 2);
  CHECK(listener.has_value());
  const auto waiting = ConnectTo(path);
  const auto not_waiting = ConnectTo(path, true);
  CHECK(waiting.has_value());
  CHECK(not_waiting.has_value());
  if (waiting && not_waiting) {
    CHECK(!IsNonBlocking(waiting->Get()));
    CHECK(IsNonBlocking(not_waiting->Get()));
  }
  CHECK(FailsWith(ConnectTo(std::string(200, 'x'), true), ENAMETOOLONG));
}

void TestAConnectionIsCloseOnExec(const ScratchTree &tree) {
  const Meeting meeting = MeetAt(tree);
  CHECK((FdFlags(meeting.client.Get()) & FD_CLOEXEC) != 0);
}

void TestAnAcceptedConnectionHasItsPeersIdentity(const ScratchTree &tree) {
  const Meeting meeting = MeetAt(tree);
  const auto taken = AcceptPeer(meeting.listener.Get());
  const Peer *peer = Taken(taken);
  CHECK(peer != nullptr);
  if (peer == nullptr) {
    return;
  }
  CHECK(peer->uid == ::getuid());
  CHECK(peer->pid == ::getpid());
  CHECK((FdFlags(peer->fd.Get()) & FD_CLOEXEC) != 0);
}

void TestAcceptingOnNoSocketIsTheErrno(const ScratchTree & /*tree*/) {
  CHECK(FailsWith(AcceptPeer(-1), EBADF));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main(int argc, char **argv) {
  TestAPacketArrivesWithItsBytes();
  TestDescriptorsArriveCloseOnExec();
  TestDescriptorsArriveInTheOrderSent();
  TestSendBorrowsTheDescriptors();
  TestAClosedPeerIsAnEmptyOptional();
  TestAnEmptyQueueGivesEagain();
  TestReceiveFlagsGoToTheSystem();
  TestAPacketOverTheLimitIsTruncated();
  TestAPacketOfExactlyTheLimitIsNotTruncated();
  TestFiveDescriptorsArrive();
  TestASixthDescriptorTruncatesThePacket();
  TestStrayControlDataIsReported();
  TestDroppedDescriptorsAreClosed();
  TestAFullQueueGivesEagainToTheCaller();
  TestSendingToAClosedPeerIsAnErrorNotASignal();
  RunTreeCases(argc, argv,
               {TestABoundSocketIsAtItsPathAndWaitsOnlyWhenAsked,
                TestBindingNeedsAPathThatFitsAndHoldsNothing,
                TestAListeningSocketIsMadeUnderTheUmaskAndItIsRestored,
                TestAListeningSocketIsNonBlockingCloseOnExecAndListens,
                TestAListeningSocketReplacesWhatWasThere,
                TestAListeningSocketFailsWithTheErrno,
                TestConnectingNeedsASocketThatIsThere,
                TestAConnectionWaitsOnlyWhenAsked, TestAConnectionIsCloseOnExec,
                TestAnAcceptedConnectionHasItsPeersIdentity,
                TestAcceptingOnNoSocketIsTheErrno});
  return check_status();
}
