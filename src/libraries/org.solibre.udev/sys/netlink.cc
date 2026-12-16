// The kernel's uevent socket: opened, received from and closed.
#include "sys/netlink.h"

#include <linux/netlink.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/uio.h>

#include <cerrno>
#include <cstddef>
#include <expected>
#include <optional>
#include <string_view>
#include <utility>

#include "core/ports.h"
#include "kit/unique_fd.h"

namespace solibre::udev {
namespace {

// The most the kernel sends in one uevent is under 4 KiB; a longer message is
// reported as truncated and dropped (R24).
constexpr std::size_t kBufferBytes = 8192;

// Whether a receive failed in a way that leaves the socket usable: a signal,
// or an overrun that lost events (ENOBUFS).
bool IsRetryable(int error) { return error == EINTR || error == ENOBUFS; }

// Receives one datagram into `message`, whose name is `sender`, trying again
// after a failure that leaves the socket usable.
ssize_t ReceiveRetrying(int fd, msghdr &message, const sockaddr_nl &sender) {
  ssize_t got = -1;
  bool retry = true;
  while (retry) {
    message.msg_namelen = sizeof(sender);
    got = ::recvmsg(fd, &message, 0);
    retry = got < 0 && IsRetryable(errno);
  }
  return got;
}

}  // namespace

NetlinkSource::NetlinkSource(kit::UniqueFd fd)
    : fd_(std::move(fd)), buffer_(kBufferBytes) {}

std::expected<NetlinkSource, int> NetlinkSource::Open(unsigned groups) {
  kit::UniqueFd fd(::socket(AF_NETLINK, SOCK_RAW | SOCK_NONBLOCK | SOCK_CLOEXEC,
                            NETLINK_KOBJECT_UEVENT));
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  sockaddr_nl address{};
  address.nl_family = AF_NETLINK;
  address.nl_groups = groups;
  // bind takes the generic address type; this one is a netlink address.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto *generic = reinterpret_cast<const sockaddr *>(&address);
  if (::bind(fd.Get(), generic, sizeof(address)) != 0) {
    return std::unexpected(errno);
  }
  return NetlinkSource(std::move(fd));
}

std::expected<std::optional<Datagram>, int> NetlinkSource::Receive() {
  sockaddr_nl sender{};
  iovec chunk{.iov_base = buffer_.data(), .iov_len = buffer_.size()};
  msghdr message{};
  message.msg_name = &sender;
  message.msg_iov = &chunk;
  message.msg_iovlen = 1;
  const ssize_t got = ReceiveRetrying(fd_.Get(), message, sender);
  if (got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
    return std::optional<Datagram>();
  }
  if (got < 0) {
    return std::unexpected(errno);
  }
  return Datagram{
      .bytes = std::string_view(buffer_.data(), static_cast<std::size_t>(got)),
      .sender = sender.nl_pid,
      .truncated = (message.msg_flags & MSG_TRUNC) != 0};
}

}  // namespace solibre::udev
