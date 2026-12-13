#include "sys/connection.h"

#include <poll.h>

#include <cerrno>
#include <expected>
#include <optional>
#include <string>
#include <utility>

#include "protocol/app.h"
#include "shared/transport.h"

// poll.h is the header musl and glibc both have; the check wants glibc's
// <sys/poll.h>, which musl turns into a warning.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::display {

namespace {

// Waits until the socket can be read or written, or has ended.
void Wait(int fd, decltype(pollfd::events) events) {
  pollfd watched{.fd = fd, .events = events, .revents = 0};
  while (::poll(&watched, 1, -1) < 0 && errno == EINTR) {
  }
}

}  // namespace

bool SendPacket(int fd, const Outgoing &packet) {
  while (true) {
    const auto sent = Send(fd, packet);
    if (sent) {
      return true;
    }
    if (sent.error() != EAGAIN && sent.error() != EINTR) {
      return false;
    }
    Wait(fd, POLLOUT);
  }
}

std::expected<std::optional<protocol::app::FromWorker>, std::string>
NextMessage(int fd) {
  while (true) {
    Wait(fd, POLLIN);
    auto received = Receive(fd, protocol::app::kMaxSize);
    if (!received) {
      if (received.error() == EINTR || received.error() == EAGAIN) {
        continue;
      }
      return std::optional<protocol::app::FromWorker>();
    }
    std::optional<Incoming> packet = *std::move(received);
    if (!packet) {
      return std::optional<protocol::app::FromWorker>();
    }
    auto message = protocol::app::DecodeFromWorker(*std::move(packet));
    if (!message) {
      return std::unexpected(message.error().problem);
    }
    return std::optional<protocol::app::FromWorker>(*std::move(message));
  }
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
