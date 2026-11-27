// Covers: toolkit-demo R55, R57, R3
//
// The toolkit's wait over a real socket pair and an `eventfd`: it returns at a
// message, at a wake from another thread and at its deadline, never before
// it, reads every whole message that came, and says when the connection has
// ended; the platform made over a socket that is there, and over one that
// is not.
#include "sys/socket_platform.h"

#include <poll.h>
#include <sys/socket.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "../../support/cxx/scratch_tree.h"
#include "core/platform.h"
#include "core/ports.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "shared/transport.h"
#include "sys/event_fd_waker.h"
#include "sys/steady_clock.h"

// The times are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::ConnectPlatform;
using solibre::toolkit::detail::ConnectPlatformAt;
using solibre::toolkit::detail::EventFdWaker;
using solibre::toolkit::detail::Received;
using solibre::toolkit::detail::SocketPlatform;
using solibre::toolkit::detail::SteadyClock;
using std::chrono::milliseconds;
using std::chrono::steady_clock;

// jscpd:ignore-start (cases repeat their setup so each reads alone)
constexpr std::size_t kWakers = 8;

struct Ends {
  solibre::kit::UniqueFd app_end;
  solibre::kit::UniqueFd worker_end;
};

Ends MakeEnds() {
  std::array<int, 2> fds{};
  Expect(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, fds.data()) ==
         0);
  return {solibre::kit::UniqueFd(fds[0]), solibre::kit::UniqueFd(fds[1])};
}
// jscpd:ignore-end

// Sends the worker's `ping` of the serial from the worker's end.
void SendPing(int worker_end, std::uint32_t serial) {
  const auto packet = app::Encode(app::Ping{serial});
  Expect(packet.has_value());
  Expect(packet && solibre::display::Send(worker_end, *packet).has_value());
}

// The serials of the pings among the received messages.
std::vector<std::uint32_t> Serials(const Received &received) {
  std::vector<std::uint32_t> serials;
  for (const auto &message : received.messages) {
    if (const auto *ping = std::get_if<app::Ping>(&message)) {
      serials.push_back(ping->serial);
    }
  }
  return serials;
}

milliseconds Since(steady_clock::time_point start) {
  return std::chrono::duration_cast<milliseconds>(steady_clock::now() - start);
}

void TestAMessageEndsTheWait() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  SendPing(ends.worker_end.Get(), 3);

  const Received received =
      platform.Wait(steady_clock::now() + milliseconds{10000});
  Expect((Serials(received) == std::vector<std::uint32_t>{3}));
  Expect(!received.ended);
}

void TestEveryWholeMessageThatCameIsRead() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  SendPing(ends.worker_end.Get(), 1);
  SendPing(ends.worker_end.Get(), 2);
  SendPing(ends.worker_end.Get(), 3);

  const Received received = platform.Wait(std::nullopt);
  Expect((Serials(received) == std::vector<std::uint32_t>{1, 2, 3}));
  Expect(!received.ended);
  // Nothing is left for the next wait to find.
  const Received next = platform.Wait(steady_clock::now());
  Expect(next.messages.empty());
}

void TestAWakeFromAnotherThreadEndsTheWait() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const auto start = steady_clock::now();
  std::thread waker([&] {
    std::this_thread::sleep_for(milliseconds{50});
    platform.Wakeup().Wake();
  });

  const Received received = platform.Wait(start + milliseconds{10000});
  waker.join();
  Expect(received.messages.empty());
  Expect(!received.ended);
  Expect(Since(start) >= milliseconds{40});
  Expect(Since(start) < milliseconds{5000});
}

void TestAWakeBeforeTheWaitEndsItAtOnceAndIsUsedUp() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  platform.Wakeup().Wake();
  platform.Wakeup().Wake();

  auto start = steady_clock::now();
  (void)platform.Wait(start + milliseconds{10000});
  Expect(Since(start) < milliseconds{5000});
  // The wakes were drained: the next wait lasts until its deadline.
  start = steady_clock::now();
  (void)platform.Wait(start + milliseconds{60});
  Expect(Since(start) >= milliseconds{60});
}

void TestTheDeadlineEndsTheWaitAndNeverBeforeIt() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  SteadyClock clock;
  for (const auto delay :
       {std::chrono::microseconds{80000}, std::chrono::microseconds{1500},
        std::chrono::microseconds{1}}) {
    const auto deadline = clock.Now() + delay;
    const Received received = platform.Wait(deadline);
    Expect(clock.Now() >= deadline);
    Expect(received.messages.empty() && !received.ended);
  }
}

void TestADeadlineThatHasPassedReturnsAtOnce() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));

  const auto start = steady_clock::now();
  const Received received = platform.Wait(start - milliseconds{500});
  Expect(Since(start) < milliseconds{1000});
  Expect(received.messages.empty() && !received.ended);
}

void TestWithNoDeadlineTheWaitLastsUntilAMessage() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const int worker_end = ends.worker_end.Get();
  std::thread sender([&] {
    std::this_thread::sleep_for(milliseconds{50});
    SendPing(worker_end, 5);
  });

  const Received received = platform.Wait(std::nullopt);
  sender.join();
  Expect((Serials(received) == std::vector<std::uint32_t>{5}));
}

void TestAClosedConnectionHasEnded() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  ends.worker_end.Reset();

  const Received received = platform.Wait(std::nullopt);
  Expect(received.ended);
  Expect(received.messages.empty());
  // The worker closing its end is an end, not a failure.
  Expect(received.failure.empty());
}

void TestMessagesSentBeforeTheCloseAreStillRead() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  SendPing(ends.worker_end.Get(), 8);
  ends.worker_end.Reset();

  const Received received = platform.Wait(std::nullopt);
  Expect((Serials(received) == std::vector<std::uint32_t>{8}));
  Expect(received.ended);
}

void TestAPacketThatIsNoMessageEndsTheConnection() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  solibre::display::Outgoing garbage;
  garbage.bytes.assign(1, static_cast<std::byte>(0xFF));
  Expect(solibre::display::Send(ends.worker_end.Get(), garbage).has_value());

  const Received received = platform.Wait(std::nullopt);
  Expect(received.ended);
  Expect(received.messages.empty());
  Expect(received.failure.starts_with("bad message: "));
}

void TestThePlatformOwnsItsPartsAndSendsOverItsSocket() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));

  Expect(platform.Out().Send(solibre::toolkit::detail::Message{app::Pong{4}},
                             nullptr));
  auto packet = solibre::display::Receive(ends.worker_end.Get(), app::kMaxSize,
                                          MSG_DONTWAIT);
  Expect(packet.has_value() && packet->has_value());
  Expect(platform.Time().Now() <= steady_clock::now());
  const std::vector<std::uint32_t> pixels{1};
  Expect(platform.Sealer().Seal(pixels, 1, 1).has_value());
}

void TestAConnectionToNothingIsNotConnected() {
  const auto here = ConnectPlatform();
  Expect(!here.has_value() && here.error() == Error::kNotConnected);
  const auto there = ConnectPlatformAt("/nonexistent/folder/socket");
  Expect(!there.has_value() && there.error() == Error::kNotConnected);
}

void TestAConnectionToASocketThatIsThereMakesAPlatform(
    const std::string &scratch) {
  const solibre::testing::ScratchTree tree(scratch);
  const std::string path = tree.Root() + "/app-socket";
  const auto listener = solibre::display::ListenAt(path, 0077, 1);
  Expect(listener.has_value());
  if (!listener) {
    return;
  }

  auto platform = ConnectPlatformAt(path);
  Expect(platform.has_value());
  auto peer = solibre::display::AcceptPeer(listener->Get());
  Expect(peer.has_value());
  if (!platform || !peer) {
    return;
  }
  const std::optional<solibre::display::Peer> accepted = *std::move(peer);
  Expect(accepted.has_value());
  if (!accepted) {
    return;
  }
  SendPing(accepted->fd.Get(), 11);
  const Received received = (*platform)->Wait(std::nullopt);
  Expect((Serials(received) == std::vector<std::uint32_t>{11}));
}

void TestTheWakerIsReadableAfterAWakeAndNotAfterADrain() {
  EventFdWaker waker;
  Expect(waker.Fd() >= 0);
  pollfd watched{.fd = waker.Fd(), .events = POLLIN, .revents = 0};
  Expect(::poll(&watched, 1, 0) == 0);

  waker.Wake();
  waker.Wake();
  watched.revents = 0;
  Expect(::poll(&watched, 1, 0) == 1);
  // However many wakes came, one drain reads them all.
  waker.Drain();
  watched.revents = 0;
  Expect(::poll(&watched, 1, 0) == 0);
}

void TestWakesFromManyThreadsAreAllSeen() {
  EventFdWaker waker;
  std::vector<std::thread> threads;
  threads.reserve(kWakers);
  for (std::size_t index = 0; index < kWakers; ++index) {
    threads.emplace_back([&] {
      for (int wake = 0; wake < 100; ++wake) {
        waker.Wake();
      }
    });
  }
  for (std::thread &thread : threads) {
    thread.join();
  }

  pollfd watched{.fd = waker.Fd(), .events = POLLIN, .revents = 0};
  Expect(::poll(&watched, 1, 0) == 1);
}

void TestTheSteadyClockOnlyGoesForward() {
  SteadyClock clock;
  const auto before = steady_clock::now();
  const auto first = clock.Now();
  const auto second = clock.Now();
  Expect(first >= before);
  Expect(second >= first);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main(int argc, char **argv) {
  const std::span<char *> args(argv, static_cast<std::size_t>(argc));
  const std::string scratch = args.size() > 1 ? args[1] : "/tmp";
  TestAMessageEndsTheWait();
  TestEveryWholeMessageThatCameIsRead();
  TestAWakeFromAnotherThreadEndsTheWait();
  TestAWakeBeforeTheWaitEndsItAtOnceAndIsUsedUp();
  TestTheDeadlineEndsTheWaitAndNeverBeforeIt();
  TestADeadlineThatHasPassedReturnsAtOnce();
  TestWithNoDeadlineTheWaitLastsUntilAMessage();
  TestAClosedConnectionHasEnded();
  TestMessagesSentBeforeTheCloseAreStillRead();
  TestAPacketThatIsNoMessageEndsTheConnection();
  TestThePlatformOwnsItsPartsAndSendsOverItsSocket();
  TestAConnectionToNothingIsNotConnected();
  TestAConnectionToASocketThatIsThereMakesAPlatform(scratch);
  TestTheWakerIsReadableAfterAWakeAndNotAfterADrain();
  TestWakesFromManyThreadsAreAllSeen();
  TestTheSteadyClockOnlyGoesForward();
  return check_status();
}
