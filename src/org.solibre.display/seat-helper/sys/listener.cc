#include "sys/listener.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "shared/protocol.h"
#include "shared/unique_fd.h"

namespace solibre::display {

namespace {

// How many descriptors one message may carry before the rest are dropped by
// the kernel: more than any request has, as it has none.
constexpr std::size_t kControlDescriptors = 8;

constexpr int kListenBacklog = 1;

// musl's CMSG_NXTHDR compares an unsigned length with a pointer difference,
// which our warnings turn into an error. The macro is the C library's, not
// ours.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wsign-compare"

// Closes every descriptor that the message's control data carries, and tells
// whether it carried any control data.
bool CloseReceivedDescriptors(msghdr &header) {
  bool any = false;
  for (cmsghdr *message = CMSG_FIRSTHDR(&header); message != nullptr;
       message = CMSG_NXTHDR(&header, message)) {
    any = true;
    // SOL_SOCKET is defined by the socket headers behind <sys/socket.h>.
    // NOLINTNEXTLINE(misc-include-cleaner)
    if (message->cmsg_level != SOL_SOCKET || message->cmsg_type != SCM_RIGHTS) {
      continue;
    }
    const std::size_t bytes = message->cmsg_len - CMSG_LEN(0);
    std::array<int, kControlDescriptors> received{};
    const std::size_t count = std::min(bytes / sizeof(int), received.size());
    std::memcpy(received.data(), CMSG_DATA(message), count * sizeof(int));
    for (const int descriptor : std::span(received).first(count)) {
      ::close(descriptor);
    }
  }
  return any;
}

#pragma clang diagnostic pop

// Calls the system call again while a signal interrupts it.
template <typename Call>
ssize_t Retry(Call call) {
  ssize_t result = call();
  while (result < 0 && errno == EINTR) {
    result = call();
  }
  return result;
}

}  // namespace

std::expected<UniqueFd, int> Bind(std::string_view path, mode_t mode,
                                  gid_t group) {
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  if (path.size() >= sizeof address.sun_path) {
    return std::unexpected(ENAMETOOLONG);
  }
  const std::span<char> name(address.sun_path);
  std::ranges::copy(path, name.begin());
  UniqueFd socket(::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0));
  if (!socket.Valid()) {
    return std::unexpected(errno);
  }
  // bind takes the generic address type.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto *generic = reinterpret_cast<const sockaddr *>(&address);
  if (::bind(socket.Get(), generic, sizeof address) != 0) {
    return std::unexpected(errno);
  }
  // The new socket belongs to root with the mode the umask left it, which
  // lets nobody else connect, until these two give it to its group.
  const std::string file(path);
  if (::fchownat(AT_FDCWD, file.c_str(), static_cast<uid_t>(-1), group,
                 AT_SYMLINK_NOFOLLOW) != 0 ||
      ::fchmodat(AT_FDCWD, file.c_str(), mode, 0) != 0) {
    return std::unexpected(errno);
  }
  return socket;
}

std::expected<void, int> Listen(int socket) {
  if (::listen(socket, kListenBacklog) != 0) {
    return std::unexpected(errno);
  }
  return {};
}

std::expected<Accepted, int> Accept(int listener) {
  UniqueFd fd(::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC));
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  ucred peer{};
  socklen_t size = sizeof peer;
  // SO_PEERCRED is defined by the socket headers behind <sys/socket.h>.
  // NOLINTNEXTLINE(misc-include-cleaner)
  if (::getsockopt(fd.Get(), SOL_SOCKET, SO_PEERCRED, &peer, &size) != 0) {
    return std::unexpected(errno);
  }
  return Accepted{std::move(fd), peer.uid};
}

std::expected<Incoming, int> Receive(int fd) {
  std::array<std::byte, kMaxRequestSize> buffer{};
  iovec vector{buffer.data(), buffer.size()};
  std::array<char, CMSG_SPACE(sizeof(int) * kControlDescriptors)> control{};
  msghdr header{};
  header.msg_iov = &vector;
  header.msg_iovlen = 1;
  header.msg_control = control.data();
  header.msg_controllen = control.size();
  const ssize_t length =
      Retry([&] { return ::recvmsg(fd, &header, MSG_CMSG_CLOEXEC); });
  if (length < 0) {
    return std::unexpected(errno);
  }
  Incoming incoming;
  incoming.closed = length == 0;
  incoming.bytes.assign(buffer.begin(), buffer.begin() + length);
  incoming.received.truncated = (header.msg_flags & MSG_TRUNC) != 0;
  incoming.received.control_data =
      CloseReceivedDescriptors(header) || (header.msg_flags & MSG_CTRUNC) != 0;
  return incoming;
}

std::expected<void, int> Send(int fd, std::span<const std::byte> bytes,
                              std::optional<int> descriptor) {
  // iovec takes a non-const pointer; sendmsg only reads through it.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
  iovec vector{const_cast<std::byte *>(bytes.data()), bytes.size()};
  std::array<char, CMSG_SPACE(sizeof(int))> control{};
  msghdr header{};
  header.msg_iov = &vector;
  header.msg_iovlen = 1;
  if (descriptor) {
    header.msg_control = control.data();
    header.msg_controllen = control.size();
    cmsghdr *message = CMSG_FIRSTHDR(&header);
    message->cmsg_level = SOL_SOCKET;
    message->cmsg_type = SCM_RIGHTS;
    message->cmsg_len = CMSG_LEN(sizeof(int));
    std::memcpy(CMSG_DATA(message), &*descriptor, sizeof(int));
  }
  const ssize_t sent = Retry(
      [&] { return ::sendmsg(fd, &header, MSG_NOSIGNAL | MSG_DONTWAIT); });
  if (sent < 0) {
    return std::unexpected(errno);
  }
  return {};
}

}  // namespace solibre::display
