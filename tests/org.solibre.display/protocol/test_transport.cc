// Covers: scene-workers R6
//
// The shared packet transport over real socket pairs: one packet with its
// descriptors, a closed peer, truncation, stray control data, a full queue and
// the descriptors a packet leaves closed.
#include "shared/transport.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <expected>
#include <optional>
#include <utility>
#include <vector>

#include "../../support/check.h"
#include "shared/unique_fd.h"

// The values below are test data: byte counts and descriptor counts, and the
// socket constants come from headers the checks don't see them in.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::Incoming;
using solibre::display::Outgoing;
using solibre::display::Receive;
using solibre::display::Send;
using solibre::display::UniqueFd;

constexpr std::size_t kMax = 64;
constexpr std::size_t kMostDescriptors = 5;

struct Pair {
  UniqueFd left;
  UniqueFd right;
};

Pair MakePair() {
  std::array<int, 2> fds{};
  CHECK(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0, fds.data()) ==
        0);
  return {UniqueFd(fds[0]), UniqueFd(fds[1])};
}

Pair MakePipe() {
  std::array<int, 2> fds{};
  CHECK(::pipe(fds.data()) == 0);
  return {UniqueFd(fds[0]), UniqueFd(fds[1])};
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

// Receives the packet that is waiting; an empty one, and a failed check, when
// none is.
Incoming Take(int fd) {
  auto received = Receive(fd, kMax);
  CHECK(received.has_value());
  if (!received.has_value()) {
    return {};
  }
  std::optional<Incoming> packet = std::move(*received);
  CHECK(packet.has_value());
  if (!packet.has_value()) {
    return {};
  }
  return std::move(*packet);
}

void SendPacket(const Pair &pair, std::size_t bytes, std::vector<int> fds) {
  const auto sent =
      Send(pair.left.Get(), Outgoing{Bytes(bytes), std::move(fds)});
  CHECK(sent.has_value());
}

void TestAPacketArrivesWithItsBytes() {
  const Pair pair = MakePair();
  SendPacket(pair, 5, {});

  const Incoming incoming = Take(pair.right.Get());

  CHECK(incoming.bytes == Bytes(5));
  CHECK(incoming.fds.empty());
  CHECK(!incoming.truncated);
  CHECK(!incoming.other_control);
}

void TestDescriptorsArriveCloseOnExec() {
  const Pair pair = MakePair();
  const Pair first = MakePipe();
  const Pair second = MakePipe();
  SendPacket(pair, 2, {first.left.Get(), second.left.Get()});

  const Incoming incoming = Take(pair.right.Get());

  CHECK(incoming.fds.size() == 2);
  if (incoming.fds.size() == 2) {
    CHECK((FdFlags(incoming.fds[0].Get()) & FD_CLOEXEC) != 0);
    CHECK((FdFlags(incoming.fds[1].Get()) & FD_CLOEXEC) != 0);
  }
}

void TestDescriptorsArriveInTheOrderSent() {
  const Pair pair = MakePair();
  const Pair first = MakePipe();
  const Pair second = MakePipe();
  SendPacket(pair, 2, {first.left.Get(), second.left.Get()});

  const Incoming incoming = Take(pair.right.Get());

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
  const Pair pair = MakePair();
  const Pair pipe = MakePipe();

  SendPacket(pair, 1, {pipe.left.Get()});

  CHECK(IsOpen(pipe.left.Get()));
}

void TestAClosedPeerIsAnEmptyOptional() {
  Pair pair = MakePair();
  pair.left.Reset();

  const auto received = Receive(pair.right.Get(), kMax);

  CHECK(received.has_value());
  if (received.has_value()) {
    CHECK(!received->has_value());
  }
}

void TestAnEmptyQueueGivesEagain() {
  const Pair pair = MakePair();

  const auto received = Receive(pair.right.Get(), kMax);

  CHECK(!received.has_value());
  if (!received.has_value()) {
    CHECK(received.error() == EAGAIN);
  }
}

void TestAPacketOverTheLimitIsTruncated() {
  const Pair pair = MakePair();
  SendPacket(pair, kMax + 10, {});

  const Incoming incoming = Take(pair.right.Get());

  CHECK(incoming.truncated);
  CHECK(incoming.bytes.size() == kMax);
}

void TestAPacketOfExactlyTheLimitIsNotTruncated() {
  const Pair pair = MakePair();
  SendPacket(pair, kMax, {});

  const Incoming incoming = Take(pair.right.Get());

  CHECK(!incoming.truncated);
  CHECK(incoming.bytes.size() == kMax);
}

// Sends one packet carrying `count` descriptors.
Incoming TakeWithDescriptors(std::size_t count) {
  const Pair pair = MakePair();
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
  const Pair pair = MakePair();
  const int on = 1;
  CHECK(::setsockopt(pair.right.Get(), SOL_SOCKET, SO_PASSCRED, &on,
                     sizeof(on)) == 0);
  SendPacket(pair, 3, {});

  const Incoming incoming = Take(pair.right.Get());

  CHECK(incoming.other_control);
  CHECK(incoming.fds.empty());
}

void TestDroppedDescriptorsAreClosed() {
  const Pair pair = MakePair();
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
  const Pair pair = MakePair();
  const int small = 4096;
  CHECK(::setsockopt(pair.left.Get(), SOL_SOCKET, SO_SNDBUF, &small,
                     sizeof(small)) == 0);
  std::optional<int> error;
  for (int i = 0; i < 100000 && !error.has_value(); ++i) {
    const auto sent = Send(pair.left.Get(), Outgoing{Bytes(kMax), {}});
    if (!sent.has_value()) {
      error = sent.error();
    }
  }

  CHECK(error.has_value());
  CHECK(error.value_or(0) == EAGAIN);
}

void TestSendingToAClosedPeerIsAnErrorNotASignal() {
  Pair pair = MakePair();
  pair.right.Reset();

  const auto sent = Send(pair.left.Get(), Outgoing{Bytes(1), {}});

  CHECK(!sent.has_value());
  if (!sent.has_value()) {
    CHECK(sent.error() == EPIPE);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestAPacketArrivesWithItsBytes();
  TestDescriptorsArriveCloseOnExec();
  TestDescriptorsArriveInTheOrderSent();
  TestSendBorrowsTheDescriptors();
  TestAClosedPeerIsAnEmptyOptional();
  TestAnEmptyQueueGivesEagain();
  TestAPacketOverTheLimitIsTruncated();
  TestAPacketOfExactlyTheLimitIsNotTruncated();
  TestFiveDescriptorsArrive();
  TestASixthDescriptorTruncatesThePacket();
  TestStrayControlDataIsReported();
  TestDroppedDescriptorsAreClosed();
  TestAFullQueueGivesEagainToTheCaller();
  TestSendingToAClosedPeerIsAnErrorNotASignal();
  return check_status();
}
