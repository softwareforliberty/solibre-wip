#include "socket_platform.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/prctl.h>
// NOLINTNEXTLINE(misc-include-cleaner)
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/paths.h>
#include <solibre/toolkit/error.h>

#include "core/platform.h"
#include "core/ports.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "shared/runtime_layout.h"
#include "shared/transport.h"

// The poll and socket headers are the ones musl and glibc both have, which
// the include check does not map to the names they declare.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::toolkit::detail {
namespace {

namespace app = display::protocol::app;

// The milliseconds to `deadline`, rounded up so that the wait never ends
// before it; -1 for no deadline, 0 for one that has passed.
int Timeout(std::optional<TimePoint> deadline, TimePoint now) {
  if (!deadline) {
    return -1;
  }
  const auto left =
      std::chrono::ceil<std::chrono::milliseconds>(*deadline - now).count();
  return static_cast<int>(std::clamp<std::int64_t>(left, 0, INT_MAX));
}

// The most a closing connection waits for the worker to close its own end.
constexpr std::chrono::milliseconds kDrainMost{300};

// Reads the packets that wait, each decoded as a message of the worker, into
// `received`, until none waits or the connection has ended.
void ReadMessages(int socket, Received &received) {
  while (true) {
    auto packet = display::Receive(socket, app::kMaxSize, MSG_DONTWAIT);
    if (!packet) {
      // Nothing more waits, or the read was interrupted.
      if (packet.error() != EAGAIN && packet.error() != EINTR) {
        received.failure =
            "cannot receive: errno " + std::to_string(packet.error());
        received.ended = true;
      }
      return;
    }
    std::optional<display::Incoming> incoming = *std::move(packet);
    if (!incoming) {
      received.ended = true;
      return;
    }
    auto message = app::DecodeFromWorker(*std::move(incoming));
    if (!message) {
      received.failure = "bad message: " + message.error().problem;
      received.ended = true;
      return;
    }
    received.messages.push_back(*std::move(message));
  }
}

}  // namespace

SocketPlatform::SocketPlatform(kit::UniqueFd socket)
    : socket_(std::move(socket)), transport_(socket_.Get()) {}

SocketPlatform::~SocketPlatform() {
  if (!socket_.Valid()) {
    return;
  }
  ::shutdown(socket_.Get(), SHUT_WR);
  const TimePoint end = clock_.Now() + kDrainMost;
  // The bound is the clock's, not `poll`'s: a worker that keeps sending
  // would otherwise keep it ready for ever.
  while (clock_.Now() < end) {
    pollfd waiting{.fd = socket_.Get(), .events = POLLIN, .revents = 0};
    const int ready = ::poll(&waiting, 1, Timeout(end, clock_.Now()));
    if (ready < 0 && errno == EINTR) {
      // A signal is no end: the drain goes on to its bound.
      continue;
    }
    if (ready <= 0) {
      return;
    }
    const auto packet =
        display::Receive(socket_.Get(), app::kMaxSize, MSG_DONTWAIT);
    if (!packet) {
      if (packet.error() == EAGAIN || packet.error() == EINTR) {
        continue;
      }
      return;
    }
    if (!packet->has_value()) {
      return;
    }
  }
}

Received SocketPlatform::Wait(std::optional<TimePoint> deadline,
                              const std::vector<int> &watched) {
  Received received;
  // The connection and the waker, then each descriptor the app watches.
  std::vector<pollfd> polled{
      pollfd{.fd = socket_.Get(), .events = POLLIN, .revents = 0},
      pollfd{.fd = waker_.Fd(), .events = POLLIN, .revents = 0}};
  for (const int descriptor : watched) {
    polled.push_back(pollfd{.fd = descriptor, .events = POLLIN, .revents = 0});
  }
  const int ready =
      ::poll(polled.data(), polled.size(), Timeout(deadline, clock_.Now()));
  if (ready <= 0) {
    return received;
  }
  if ((polled.at(1).revents & POLLIN) != 0) {
    waker_.Drain();
  }
  if (polled.at(0).revents != 0) {
    ReadMessages(socket_.Get(), received);
  }
  // Readable, at end of file, hung up or in error: any event but POLLNVAL
  // would be a watched descriptor to read; one that was closed under the
  // watch is named too, so its handler learns of it.
  for (std::size_t at = 0; at < watched.size(); ++at) {
    if (polled.at(at + 2).revents != 0) {
      received.ready.push_back(watched.at(at));
    }
  }
  return received;
}

std::expected<std::unique_ptr<Platform>, Error> ConnectPlatformAt(
    std::string_view path) {
  auto socket = display::ConnectTo(path);
  if (!socket) {
    return std::unexpected(Error::kNotConnected);
  }
  return std::make_unique<SocketPlatform>(*std::move(socket));
}

namespace {

// The descriptor a start hands an app its connection on (desktop R7).
constexpr int kConnectionFd = 3;

// Whether descriptor 3 is a connected `SOCK_SEQPACKET` socket, which the core
// made for this app's start.
bool ThirdIsConnection() {
  int type = 0;
  socklen_t size = sizeof type;
  sockaddr_storage peer{};
  socklen_t peer_size = sizeof peer;
  return ::getsockopt(kConnectionFd, SOL_SOCKET, SO_TYPE, &type, &size) == 0 &&
         type == SOCK_SEQPACKET &&
         // getpeername takes the generic address type.
         // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
         ::getpeername(kConnectionFd, reinterpret_cast<sockaddr *>(&peer),
                       &peer_size) == 0;
}

// Moves descriptor 3 to one that closes on `exec` and closes 3, so no program
// the app starts inherits its connection. Nothing when it fails.
std::optional<kit::UniqueFd> MoveConnection() {
  // Past the descriptors a start passes, so that nothing later takes 3 again.
  constexpr int kLeastMoved = 10;
  // fcntl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const int moved = ::fcntl(kConnectionFd, F_DUPFD_CLOEXEC, kLeastMoved);
  if (moved < 0) {
    return std::nullopt;
  }
  static_cast<void>(::close(kConnectionFd));
  return kit::UniqueFd(moved);
}

}  // namespace

std::expected<std::unique_ptr<Platform>, Error> ConnectPlatform() {
  // From here on no other app process can trace this one or take its
  // descriptors (desktop R7).
  // prctl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  static_cast<void>(::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0));
  if (ThirdIsConnection()) {
    auto moved = MoveConnection();
    if (!moved) {
      return std::unexpected(Error::kNotConnected);
    }
    return std::make_unique<SocketPlatform>(*std::move(moved));
  }
  const std::string path = std::string(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE) +
                           '/' + std::string(display::kAppSocketPath);
  return ConnectPlatformAt(path);
}

}  // namespace solibre::toolkit::detail
// NOLINTEND(misc-include-cleaner)
