#include "transport.h"

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "kit/unique_fd.h"

namespace solibre::display {

namespace {

// The control buffer of one packet, aligned for `cmsghdr`, with room for the
// most descriptors a packet carries.
struct alignas(cmsghdr) Control {
  std::array<char, CMSG_SPACE(sizeof(int) * kMaxDescriptors)> bytes{};
};

// The control messages are laid out by the C library's macros, which do
// pointer arithmetic, and take their constants from headers the checks don't
// see the symbols in. musl's CMSG_NXTHDR also compares an unsigned length with
// a pointer difference.
// NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic,misc-include-cleaner)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wsign-compare"

// Takes the descriptors of the control messages as `kit::UniqueFd`s, so that a
// packet that is rejected closes them, and notes any other control message.
void TakeDescriptors(msghdr &header, Incoming &incoming) {
  for (cmsghdr *c = CMSG_FIRSTHDR(&header); c != nullptr;
       c = CMSG_NXTHDR(&header, c)) {
    if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS) {
      incoming.other_control = true;
      continue;
    }
    const std::size_t count = (c->cmsg_len - CMSG_LEN(0)) / sizeof(int);
    for (std::size_t i = 0; i < count; ++i) {
      int fd = -1;
      std::memcpy(&fd, CMSG_DATA(c) + i * sizeof(int), sizeof(int));
      incoming.fds.emplace_back(fd);
    }
  }
}

#pragma clang diagnostic pop
// NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic,misc-include-cleaner)

// Restores the umask when it goes out of scope.
class UmaskScope {
 public:
  explicit UmaskScope(std::uint32_t mask) : previous_(::umask(mask)) {}
  ~UmaskScope() { ::umask(previous_); }
  UmaskScope(const UmaskScope &) = delete;
  UmaskScope &operator=(const UmaskScope &) = delete;
  UmaskScope(UmaskScope &&) = delete;
  UmaskScope &operator=(UmaskScope &&) = delete;

 private:
  mode_t previous_;
};

// jscpd:ignore-start (the service kit's seqpacket.cc reads the same address;
// the display's transport keeps its own, as the helpers and the worker link no
// kit archive) The address of the socket file at `path`; `ENAMETOOLONG` when it
// does not fit an address.
std::expected<sockaddr_un, int> AddressOf(std::string_view path) {
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  if (path.size() >= sizeof address.sun_path) {
    return std::unexpected(ENAMETOOLONG);
  }
  const std::span<char> name(address.sun_path);
  std::ranges::copy(path, name.begin());
  return address;
}
// jscpd:ignore-end

// A new `SOCK_SEQPACKET` socket, close-on-exec, with the other flags given.
kit::UniqueFd NewSocket(int flags) {
  return kit::UniqueFd(
      ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | flags, 0));
}

// A new socket given the address of `path` by `apply`, `::bind` or
// `::connect`; closed again when `apply` fails.
std::expected<kit::UniqueFd, int> OpenAndApply(
    std::string_view path, bool non_blocking,
    int (*apply)(int, const sockaddr *, socklen_t)) {
  const auto address = AddressOf(path);
  if (!address) {
    return std::unexpected(address.error());
  }
  kit::UniqueFd socket = NewSocket(non_blocking ? SOCK_NONBLOCK : 0);
  if (!socket.Valid()) {
    return std::unexpected(errno);
  }
  // Both calls take the generic address type.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto *generic = reinterpret_cast<const sockaddr *>(&*address);
  if (apply(socket.Get(), generic, sizeof *address) != 0) {
    return std::unexpected(errno);
  }
  return socket;
}

}  // namespace

std::expected<std::optional<Incoming>, int> Receive(int fd,
                                                    std::size_t max_size,
                                                    int flags) {
  Incoming incoming;
  // One byte more than the limit, so that a longer packet shows itself.
  incoming.bytes.resize(max_size + 1);
  iovec vec{.iov_base = incoming.bytes.data(),
            .iov_len = incoming.bytes.size()};
  Control control;
  msghdr header{};
  header.msg_iov = &vec;
  header.msg_iovlen = 1;
  header.msg_control = control.bytes.data();
  // Room for exactly the most descriptors: the padding that `CMSG_SPACE` adds
  // would hold a sixth, and a packet with too many must set `MSG_CTRUNC`.
  header.msg_controllen = CMSG_LEN(sizeof(int) * kMaxDescriptors);
  const ssize_t got = ::recvmsg(fd, &header, MSG_CMSG_CLOEXEC | flags);
  if (got < 0) {
    return std::unexpected(errno);
  }
  TakeDescriptors(header, incoming);
  if (got == 0 && incoming.fds.empty()) {
    return std::optional<Incoming>();
  }
  const auto size = static_cast<std::size_t>(got);
  incoming.truncated =
      (header.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) != 0 || size > max_size;
  incoming.bytes.resize(std::min(size, max_size));
  return std::optional<Incoming>(std::move(incoming));
}

// NOLINTBEGIN(misc-include-cleaner)
std::expected<void, int> Send(int fd, const Outgoing &outgoing) {
  // `sendmsg` takes a writable buffer it never writes.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
  iovec vec{.iov_base = const_cast<std::byte *>(outgoing.bytes.data()),
            .iov_len = outgoing.bytes.size()};
  Control control;
  msghdr header{};
  header.msg_iov = &vec;
  header.msg_iovlen = 1;
  if (!outgoing.fds.empty()) {
    const std::size_t bytes = sizeof(int) * outgoing.fds.size();
    header.msg_control = control.bytes.data();
    header.msg_controllen = static_cast<socklen_t>(CMSG_SPACE(bytes));
    cmsghdr *c = CMSG_FIRSTHDR(&header);
    c->cmsg_level = SOL_SOCKET;
    c->cmsg_type = SCM_RIGHTS;
    c->cmsg_len = static_cast<socklen_t>(CMSG_LEN(bytes));
    std::memcpy(CMSG_DATA(c), outgoing.fds.data(), bytes);
  }
  if (::sendmsg(fd, &header, MSG_DONTWAIT | MSG_NOSIGNAL) < 0) {
    return std::unexpected(errno);
  }
  return {};
}
// NOLINTEND(misc-include-cleaner)

std::expected<kit::UniqueFd, int> BindAt(std::string_view path,
                                         bool non_blocking) {
  return OpenAndApply(path, non_blocking, ::bind);
}

std::expected<kit::UniqueFd, int> ConnectTo(std::string_view path,
                                            bool non_blocking) {
  return OpenAndApply(path, non_blocking, ::connect);
}

std::expected<kit::UniqueFd, int> ListenAt(std::string_view path,
                                           std::uint32_t umask, int backlog) {
  if (::unlink(std::string(path).c_str()) != 0 && errno != ENOENT) {
    return std::unexpected(errno);
  }
  const UmaskScope scope(umask);
  auto socket = BindAt(path, true);
  if (socket && ::listen(socket->Get(), backlog) != 0) {
    return std::unexpected(errno);
  }
  return socket;
}

std::expected<std::optional<Peer>, int> AcceptPeer(int listener) {
  kit::UniqueFd fd(::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC));
  if (!fd.Valid()) {
    const int error = errno;
    if (error == EAGAIN || error == EINTR || error == ECONNABORTED) {
      return std::nullopt;
    }
    return std::unexpected(error);
  }
  // jscpd:ignore-start (the kit's Accept reads the same credentials, but gives
  // the uid alone; this one gives the pid too)
  ucred peer{};
  socklen_t size = sizeof peer;
  // SO_PEERCRED is defined by the socket headers behind <sys/socket.h>.
  // NOLINTNEXTLINE(misc-include-cleaner)
  if (::getsockopt(fd.Get(), SOL_SOCKET, SO_PEERCRED, &peer, &size) != 0) {
    return std::unexpected(errno);
  }
  // jscpd:ignore-end
  return Peer{.fd = std::move(fd), .uid = peer.uid, .pid = peer.pid};
}

}  // namespace solibre::display
