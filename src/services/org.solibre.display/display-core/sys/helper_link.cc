#include "sys/helper_link.h"

#include <poll.h>
#include <sys/socket.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <utility>

#include "kit/unique_fd.h"
#include "shared/transport.h"

// The socket constants come from headers behind <sys/socket.h>.
// NOLINTBEGIN(misc-include-cleaner)

// `SO_PEERPIDFD` is Linux 6.5's; the toolchain's headers may not have it yet.
#ifndef SO_PEERPIDFD
#define SO_PEERPIDFD 77
#endif

namespace solibre::display {

std::expected<void, int> HelperLink::TryConnect() {
  Close();
  auto socket = ConnectTo(path_, true);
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
  pidfd_ = kit::UniqueFd(pidfd);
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
    pollfd waiting{.fd = socket_.Get(), .events = POLLIN, .revents = 0};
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
  pollfd waiting{.fd = pidfd_.Get(), .events = POLLIN, .revents = 0};
  return ::poll(&waiting, 1, 0) > 0;
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
