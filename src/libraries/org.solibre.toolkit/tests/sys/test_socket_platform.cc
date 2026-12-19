// Covers: toolkit-demo R55, R57, R3, desktop R7
//
// The toolkit's wait over a real socket pair and an `eventfd`: it returns at a
// message, at a wake from another thread and at its deadline, never before
// it, reads every whole message that came, and says when the connection has
// ended; the platform made over a socket that is there, and over one that
// is not.
#include "sys/socket_platform.h"

#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/child_process.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "core/platform.h"
#include "core/ports.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "shared/transport.h"
#include "socket_ends.h"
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
using solibre::toolkit::testing::Ends;
using solibre::toolkit::testing::MakeEnds;
using std::chrono::milliseconds;
using std::chrono::steady_clock;

constexpr std::size_t kWakers = 8;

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

// Closes the worker's end at the end of its scope, so a platform declared
// before it finds the end of file at once as it drains and no test waits out
// the drain's bound for a peer that is there.
class ClosesWorkerEnd {
 public:
  explicit ClosesWorkerEnd(Ends &ends) : ends_(&ends) {}
  ClosesWorkerEnd(const ClosesWorkerEnd &) = delete;
  ClosesWorkerEnd &operator=(const ClosesWorkerEnd &) = delete;
  ClosesWorkerEnd(ClosesWorkerEnd &&) = delete;
  ClosesWorkerEnd &operator=(ClosesWorkerEnd &&) = delete;
  ~ClosesWorkerEnd() { ends_->worker_end.Reset(); }

 private:
  Ends *ends_;
};

milliseconds Since(steady_clock::time_point start) {
  return std::chrono::duration_cast<milliseconds>(steady_clock::now() - start);
}

void TestAMessageEndsTheWait() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const ClosesWorkerEnd closes(ends);
  SendPing(ends.worker_end.Get(), 3);

  const Received received =
      platform.Wait(steady_clock::now() + milliseconds{10000}, {});
  Expect((Serials(received) == std::vector<std::uint32_t>{3}));
  Expect(!received.ended);
}

void TestEveryWholeMessageThatCameIsRead() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const ClosesWorkerEnd closes(ends);
  SendPing(ends.worker_end.Get(), 1);
  SendPing(ends.worker_end.Get(), 2);
  SendPing(ends.worker_end.Get(), 3);

  const Received received = platform.Wait(std::nullopt, {});
  Expect((Serials(received) == std::vector<std::uint32_t>{1, 2, 3}));
  Expect(!received.ended);
  // Nothing is left for the next wait to find.
  const Received next = platform.Wait(steady_clock::now(), {});
  Expect(next.messages.empty());
}

// Covers: toolkit-parts R17: a watched descriptor that is readable ends the
// wait and is named, and one that is not is left out.
void TestAReadableWatchedDescriptorEndsTheWaitAndIsNamed() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const ClosesWorkerEnd closes(ends);
  std::array<int, 2> raw{-1, -1};
  Expect(::pipe(raw.data()) == 0);
  const solibre::kit::UniqueFd readable(raw.at(0));
  solibre::kit::UniqueFd readable_writer(raw.at(1));
  Expect(::pipe(raw.data()) == 0);
  const solibre::kit::UniqueFd quiet(raw.at(0));
  solibre::kit::UniqueFd quiet_writer(raw.at(1));
  Expect(::write(readable_writer.Get(), "x", 1) == 1);

  const Received received = platform.Wait(
      steady_clock::now() + milliseconds{10000}, {quiet.Get(), readable.Get()});

  Expect((received.ready == std::vector<int>{readable.Get()}));
  Expect(received.messages.empty() && !received.ended);
  // A descriptor at end of file is ready too.
  readable_writer.Reset();
  quiet_writer.Reset();
  char byte = 0;
  Expect(::read(readable.Get(), &byte, 1) == 1);
  const Received eof = platform.Wait(std::nullopt, {readable.Get()});
  Expect((eof.ready == std::vector<int>{readable.Get()}));
}

void TestAWakeFromAnotherThreadEndsTheWait() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const ClosesWorkerEnd closes(ends);
  const auto start = steady_clock::now();
  std::thread waker([&] {
    std::this_thread::sleep_for(milliseconds{50});
    platform.Wakeup().Wake();
  });

  const Received received = platform.Wait(start + milliseconds{10000}, {});
  waker.join();
  Expect(received.messages.empty());
  Expect(!received.ended);
  Expect(Since(start) >= milliseconds{40});
  Expect(Since(start) < milliseconds{5000});
}

void TestAWakeBeforeTheWaitEndsItAtOnceAndIsUsedUp() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const ClosesWorkerEnd closes(ends);
  platform.Wakeup().Wake();
  platform.Wakeup().Wake();

  auto start = steady_clock::now();
  (void)platform.Wait(start + milliseconds{10000}, {});
  Expect(Since(start) < milliseconds{5000});
  // The wakes were drained: the next wait lasts until its deadline.
  start = steady_clock::now();
  (void)platform.Wait(start + milliseconds{60}, {});
  Expect(Since(start) >= milliseconds{60});
}

void TestTheDeadlineEndsTheWaitAndNeverBeforeIt() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const ClosesWorkerEnd closes(ends);
  SteadyClock clock;
  for (const auto delay :
       {std::chrono::microseconds{80000}, std::chrono::microseconds{1500},
        std::chrono::microseconds{1}}) {
    const auto deadline = clock.Now() + delay;
    const Received received = platform.Wait(deadline, {});
    Expect(clock.Now() >= deadline);
    Expect(received.messages.empty() && !received.ended);
  }
}

void TestADeadlineThatHasPassedReturnsAtOnce() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const ClosesWorkerEnd closes(ends);

  const auto start = steady_clock::now();
  const Received received = platform.Wait(start - milliseconds{500}, {});
  Expect(Since(start) < milliseconds{1000});
  Expect(received.messages.empty() && !received.ended);
}

void TestWithNoDeadlineTheWaitLastsUntilAMessage() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const ClosesWorkerEnd closes(ends);
  const int worker_end = ends.worker_end.Get();
  std::thread sender([&] {
    std::this_thread::sleep_for(milliseconds{50});
    SendPing(worker_end, 5);
  });

  const Received received = platform.Wait(std::nullopt, {});
  sender.join();
  Expect((Serials(received) == std::vector<std::uint32_t>{5}));
}

void TestAClosedConnectionHasEnded() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const ClosesWorkerEnd closes(ends);
  ends.worker_end.Reset();

  const Received received = platform.Wait(std::nullopt, {});
  Expect(received.ended);
  Expect(received.messages.empty());
  // The worker closing its end is an end, not a failure.
  Expect(received.failure.empty());
}

void TestMessagesSentBeforeTheCloseAreStillRead() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const ClosesWorkerEnd closes(ends);
  SendPing(ends.worker_end.Get(), 8);
  ends.worker_end.Reset();

  const Received received = platform.Wait(std::nullopt, {});
  Expect((Serials(received) == std::vector<std::uint32_t>{8}));
  Expect(received.ended);
}

// Covers: toolkit-parts R14: what the app sent before it ended reaches the
// worker even when the worker's ping came too late to be read. A close with a
// packet unread resets the worker's end, whose next read then fails before it
// finds what was sent, so the app's last messages (its windows' destroys) would
// be lost.
void TestWhatTheAppSentIsReadAfterItEndsWithAPingUnread() {
  Ends ends = MakeEnds();
  {
    SocketPlatform platform(std::move(ends.app_end));
    SendPing(ends.worker_end.Get(), 7);
    Expect(platform.Out().Send(app::Commit{}, nullptr));
    // The worker is done sending: the drain then ends at its end of file, and
    // the worker's end still reads what the app sent.
    Expect(::shutdown(ends.worker_end.Get(), SHUT_WR) == 0);
  }

  auto packet = solibre::display::Receive(ends.worker_end.Get(), app::kMaxSize,
                                          MSG_DONTWAIT);
  Expect(packet.has_value() && packet->has_value());
  if (!packet.has_value() || !packet->has_value()) {
    return;
  }
  // The early return above is the check of both optionals.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  const auto message = app::DecodeFromApp(*std::move(*packet));
  Expect(message.has_value() && std::holds_alternative<app::Commit>(*message));
}

// Covers: toolkit-parts R14: the drain ends at its bound, 300 ms, whatever the
// worker sends meanwhile.
void TestTheDrainEndsAtItsBoundWhileTheWorkerKeepsSending() {
  Ends ends = MakeEnds();
  const auto limit = steady_clock::now() + milliseconds{1500};
  std::atomic<bool> stop{false};
  std::thread worker([&ends, &stop, limit] {
    while (!stop.load() && steady_clock::now() < limit) {
      const auto packet = app::Encode(app::Ping{1});
      if (packet) {
        [[maybe_unused]] const auto sent =
            solibre::display::Send(ends.worker_end.Get(), *packet);
      }
    }
  });
  const auto start = steady_clock::now();
  { const SocketPlatform platform(std::move(ends.app_end)); }
  const milliseconds took = Since(start);
  stop.store(true);
  worker.join();

  Expect(took < milliseconds{1000});
}

void IgnoreTheSignal(int /*signal*/) {}

// Covers: toolkit-parts R14: a signal that comes during the drain does not
// end it before the worker has closed.
void TestASignalDuringTheDrainDoesNotEndIt() {
  Ends ends = MakeEnds();
  struct sigaction handler {};
  handler.sa_handler = IgnoreTheSignal;
  ::sigemptyset(&handler.sa_mask);
  struct sigaction before {};
  Expect(::sigaction(SIGUSR1, &handler, &before) == 0);
  const pthread_t drained = ::pthread_self();
  std::thread worker([&ends, drained] {
    std::this_thread::sleep_for(milliseconds{20});
    ::pthread_kill(drained, SIGUSR1);
    std::this_thread::sleep_for(milliseconds{80});
    ends.worker_end.Reset();
  });
  const auto start = steady_clock::now();
  { const SocketPlatform platform(std::move(ends.app_end)); }
  const milliseconds took = Since(start);
  worker.join();
  Expect(::sigaction(SIGUSR1, &before, nullptr) == 0);

  Expect(took >= milliseconds{90});
}

void TestAPacketThatIsNoMessageEndsTheConnection() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const ClosesWorkerEnd closes(ends);
  solibre::display::Outgoing garbage;
  garbage.bytes.assign(1, static_cast<std::byte>(0xFF));
  Expect(solibre::display::Send(ends.worker_end.Get(), garbage).has_value());

  const Received received = platform.Wait(std::nullopt, {});
  Expect(received.ended);
  Expect(received.messages.empty());
  Expect(received.failure.starts_with("bad message: "));
}

void TestThePlatformOwnsItsPartsAndSendsOverItsSocket() {
  Ends ends = MakeEnds();
  SocketPlatform platform(std::move(ends.app_end));
  const ClosesWorkerEnd closes(ends);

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

// The app socket in a scratch folder, listened at; it has to work.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct AppSocket {
  explicit AppSocket(const std::string &scratch)
      : tree(scratch),
        path(tree.Root() + "/app-socket"),
        listener(solibre::display::ListenAt(path, 0077, 1)) {
    Expect(listener.has_value());
  }

  solibre::testing::ScratchTree tree;
  std::string path;
  decltype(solibre::display::ListenAt(path, 0077, 1)) listener;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestAConnectionToASocketThatIsThereMakesAPlatform(
    const std::string &scratch) {
  const AppSocket socket(scratch);
  if (!socket.listener) {
    return;
  }

  auto platform = ConnectPlatformAt(socket.path);
  Expect(platform.has_value());
  auto peer = solibre::display::AcceptPeer(socket.listener->Get());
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
  const Received received = (*platform)->Wait(std::nullopt, {});
  Expect((Serials(received) == std::vector<std::uint32_t>{11}));
}

// The descriptor a start hands an app its connection on (desktop R7).
constexpr int kConnectionFd = 3;
// Past this one, no descriptor of the tests' process is kept in a child.
constexpr int kLastFd = 255;

// The descriptor flags of `fd`, negative when it is not open.
int FdFlags(int fd) {
  // fcntl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::fcntl(fd, F_GETFD);
}

// Whether `fd` is open.
bool IsOpen(int fd) { return FdFlags(fd) >= 0; }

// Sets or reads whether the process may be traced and dumped.
void SetDumpable(bool dumpable) {
  // prctl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  Expect(::prctl(PR_SET_DUMPABLE, dumpable ? 1 : 0, 0, 0, 0) == 0);
}

bool IsDumpable() {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::prctl(PR_GET_DUMPABLE, 0, 0, 0, 0) == 1;
}

// Whether `fd` is a socket with a peer.
bool IsConnectedSocket(int fd) {
  sockaddr_storage peer{};
  socklen_t size = sizeof peer;
  // getpeername takes the generic address type.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return ::getpeername(fd, reinterpret_cast<sockaddr *>(&peer), &size) == 0;
}

// Closes every descriptor from `first` on, in a child that is to hold only
// what a start would hand it.
void CloseFrom(int first) {
  for (int fd = first; fd <= kLastFd; ++fd) {
    static_cast<void>(::close(fd));
  }
}

// Makes `fd` the descriptor 3 of this process and closes the rest above 2.
void KeepOnlyAsFd3(int fd) {
  if (fd != kConnectionFd) {
    Expect(::dup2(fd, kConnectionFd) == kConnectionFd);
  }
  CloseFrom(kConnectionFd + 1);
}

// Whether every descriptor above 2 that is open closes on `exec`.
bool AllCloseOnExec() {
  for (int fd = kConnectionFd; fd <= kLastFd; ++fd) {
    const int flags = FdFlags(fd);
    if (flags >= 0 && (flags & FD_CLOEXEC) == 0) {
      return false;
    }
  }
  return true;
}

// Checks, in a child of the test's own, what `ConnectPlatform` does to a
// connection on fd 3: exit status 0 when all hold. The child ends in a shell
// that fails when it holds any descriptor above 2.
int ConnectOnFd3AndExec(int connection) {
  KeepOnlyAsFd3(connection);
  const auto platform = ConnectPlatform();
  constexpr int kNoPlatform = 11;
  constexpr int kFd3Connected = 12;
  constexpr int kInheritable = 13;
  constexpr int kNoSend = 14;
  constexpr int kNotExecuted = 15;
  if (!platform) {
    return kNoPlatform;
  }
  // Fd 3 may be taken again by what the platform opened, but not by the
  // connection.
  if (IsConnectedSocket(kConnectionFd)) {
    return kFd3Connected;
  }
  if (!AllCloseOnExec()) {
    return kInheritable;
  }
  if (!(*platform)->Out().Send(solibre::toolkit::detail::Message{app::Pong{9}},
                               nullptr)) {
    return kNoSend;
  }
  // The shell exits 1 when it holds a descriptor above 2. execl is variadic.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  ::execl("/bin/sh", "sh", "-c",  // flawfinder: ignore
          "for f in /proc/self/fd/[0-9]*; do "
          "[ \"${f##*/}\" -gt 2 ] && [ -e \"$f\" ] && exit 1; done; exit 0",
          static_cast<char *>(nullptr));
  return kNotExecuted;
}

// Covers: desktop R7: a connection on fd 3 is the app's: moved to a
// descriptor that closes on `exec` and closed at 3, and what is sent over it
// reaches its other end.
void TestAConnectionOnFd3IsMovedAndNoProgramTheAppStartsHoldsIt() {
  Ends ends = MakeEnds();
  const int worker_end = ends.worker_end.Get();

  const int status = solibre::testing::RunInChild(
      [&ends] { return ConnectOnFd3AndExec(ends.app_end.Get()); });

  Expect(status == 0);
  auto packet =
      solibre::display::Receive(worker_end, app::kMaxSize, MSG_DONTWAIT);
  Expect(packet.has_value() && packet->has_value());
  auto received = std::move(packet).value_or(std::nullopt);
  if (!received.has_value()) {
    return;
  }
  const auto message = app::DecodeFromApp(*std::move(received));
  Expect(message.has_value() && std::holds_alternative<app::Pong>(*message));
}

// What `ConnectPlatform` gives with `other` on fd 3, and whether fd 3 is
// still the same open descriptor afterwards: 0 when it is and the connection
// was refused, as there is no display here.
int ConnectWithOtherOnFd3(int other) {
  KeepOnlyAsFd3(other);
  struct stat before {};
  struct stat after {};
  constexpr int kNoStat = 21;
  constexpr int kConnected = 22;
  constexpr int kClosed = 23;
  constexpr int kChanged = 24;
  if (::fstat(kConnectionFd, &before) != 0) {
    return kNoStat;
  }
  const auto platform = ConnectPlatform();
  if (platform) {
    return kConnected;
  }
  if (::fstat(kConnectionFd, &after) != 0) {
    return kClosed;
  }
  return before.st_ino == after.st_ino && before.st_dev == after.st_dev
             ? 0
             : kChanged;
}

// Covers: desktop R7: an fd 3 that is not the connection is left open.
void TestAnotherFd3IsLeftOpen() {
  std::array<int, 2> pipe_ends{};
  Expect(::pipe2(pipe_ends.data(), O_CLOEXEC) == 0);
  const solibre::kit::UniqueFd read_end(pipe_ends[0]);
  const solibre::kit::UniqueFd write_end(pipe_ends[1]);
  const int pipe_status = solibre::testing::RunInChild(
      [&read_end] { return ConnectWithOtherOnFd3(read_end.Get()); });
  Expect(pipe_status == 0);

  // A socket of the right type that is connected to nothing.
  const solibre::kit::UniqueFd unconnected(
      ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0));
  Expect(unconnected.Valid());
  const int socket_status = solibre::testing::RunInChild(
      [&unconnected] { return ConnectWithOtherOnFd3(unconnected.Get()); });
  Expect(socket_status == 0);
}

// Covers: desktop R7: from `ConnectPlatform` on the process is not
// dumpable, whether or not a connection was made.
void TestTheProcessIsNotDumpableOnceItHasConnected() {
  const int status = solibre::testing::RunInChild([] {
    constexpr int kDumpableBefore = 31;
    constexpr int kDumpableAfter = 32;
    SetDumpable(true);
    if (!IsDumpable()) {
      return kDumpableBefore;
    }
    const auto platform = ConnectPlatform();
    return IsDumpable() ? kDumpableAfter : 0;
  });

  Expect(status == 0);
}

// Covers: desktop R7: a connection to the app socket closes on `exec` too.
void TestAConnectionToTheAppSocketClosesOnExec(const std::string &scratch) {
  const AppSocket socket(scratch);
  if (!socket.listener) {
    return;
  }
  const int status = solibre::testing::RunInChild([&path = socket.path] {
    constexpr int kNotMade = 41;
    constexpr int kInheritable = 42;
    constexpr int kNoDescriptor = 43;
    CloseFrom(kConnectionFd);
    const auto platform = ConnectPlatformAt(path);
    if (!platform) {
      return kNotMade;
    }
    if (!IsOpen(kConnectionFd)) {
      return kNoDescriptor;
    }
    return AllCloseOnExec() ? 0 : kInheritable;
  });

  Expect(status == 0);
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
  TestAReadableWatchedDescriptorEndsTheWaitAndIsNamed();
  TestAWakeFromAnotherThreadEndsTheWait();
  TestAWakeBeforeTheWaitEndsItAtOnceAndIsUsedUp();
  TestTheDeadlineEndsTheWaitAndNeverBeforeIt();
  TestADeadlineThatHasPassedReturnsAtOnce();
  TestWithNoDeadlineTheWaitLastsUntilAMessage();
  TestAClosedConnectionHasEnded();
  TestMessagesSentBeforeTheCloseAreStillRead();
  TestWhatTheAppSentIsReadAfterItEndsWithAPingUnread();
  TestTheDrainEndsAtItsBoundWhileTheWorkerKeepsSending();
  TestASignalDuringTheDrainDoesNotEndIt();
  TestAPacketThatIsNoMessageEndsTheConnection();
  TestThePlatformOwnsItsPartsAndSendsOverItsSocket();
  TestAConnectionToNothingIsNotConnected();
  TestAConnectionToASocketThatIsThereMakesAPlatform(scratch);
  TestAConnectionOnFd3IsMovedAndNoProgramTheAppStartsHoldsIt();
  TestAnotherFd3IsLeftOpen();
  TestTheProcessIsNotDumpableOnceItHasConnected();
  TestAConnectionToTheAppSocketClosesOnExec(scratch);
  TestTheWakerIsReadableAfterAWakeAndNotAfterADrain();
  TestWakesFromManyThreadsAreAllSeen();
  TestTheSteadyClockOnlyGoesForward();
  return check_status();
}
