#include "sys/helper_link.h"

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <optional>
#include <string>
#include <utility>

#include "shared/transport.h"
#include "shared/unique_fd.h"

// The socket constants come from headers behind <sys/socket.h>.
// NOLINTBEGIN(misc-include-cleaner)

// `SO_PEERPIDFD` is Linux 6.5's; the toolchain's headers may not have it yet.
#ifndef SO_PEERPIDFD
#define SO_PEERPIDFD 77
#endif

namespace solibre::display {

namespace {

// A non-blocking `SOCK_SEQPACKET` socket connected to `path`; the errno when
// it cannot be.
std::expected<UniqueFd, int> ConnectNonBlocking(const std::string &path) {
  sockaddr_un address{};
  if (path.size() >= sizeof(address.sun_path)) {
    return std::unexpected(ENAMETOOLONG);
  }
  address.sun_family = AF_UNIX;
  std::ranges::copy(path, std::begin(address.sun_path));
  UniqueFd socket(
      ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
  if (!socket.Valid()) {
    return std::unexpected(errno);
  }
  // The system's socket calls take the generic address type.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto *generic = reinterpret_cast<const sockaddr *>(&address);
  if (::connect(socket.Get(), generic, sizeof address) != 0) {
    return std::unexpected(errno);
  }
  return socket;
}

}  // namespace

std::expected<void, int> HelperLink::TryConnect() {
  Close();
  auto socket = ConnectNonBlocking(path_);
  if (!socket) {
    return std::unexpected(socket.error());
  }
  int pidfd = -1;
  socklen_t size = sizeof pidfd;
  if (::getsockopt(socket->Get(), SOL_SOCKET, SO_PEERPIDFD, &pidfd, &size) !=
      0) {
    return std::unexpected(errno);
  }
  socket_ = *std::move(socket);
  pidfd_ = UniqueFd(pidfd);
  return {};
}

std::expected<void, int> HelperLink::Send(const Outgoing &packet) const {
  return solibre::display::Send(socket_.Get(), packet);
}

std::expected<std::optional<Incoming>, int> HelperLink::ReceiveWithin(
    std::size_t max_size, std::chrono::milliseconds within) const {
  const auto deadline = std::chrono::steady_clock::now() + within;
  while (true) {
    // Rounded up, so that a wait never ends before its bound.
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now());
    pollfd waiting{socket_.Get(), POLLIN, 0};
    const int ready = ::poll(
        &waiting, 1, static_cast<int>(std::max<std::int64_t>(left.count(), 0)));
    if (ready > 0) {
      return ReceiveQueued(max_size);
    }
    if (ready == 0) {
      return std::unexpected(ETIMEDOUT);
    }
    if (errno != EINTR) {
      return std::unexpected(errno);
    }
  }
}

std::expected<std::optional<Incoming>, int> HelperLink::ReceiveQueued(
    std::size_t max_size) const {
  return solibre::display::Receive(socket_.Get(), max_size, MSG_DONTWAIT);
}

bool HelperLink::ProcessEnded() const {
  if (!pidfd_.Valid()) {
    return false;
  }
  pollfd waiting{pidfd_.Get(), POLLIN, 0};
  return ::poll(&waiting, 1, 0) > 0;
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
