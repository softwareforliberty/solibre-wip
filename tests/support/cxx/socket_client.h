// The other end of the helper socket, for the tests: connecting, sending and
// receiving with descriptors, and pipes whose far end shows whether every copy
// of a descriptor has been closed.
#ifndef SOLIBRE_TESTS_SUPPORT_SOCKET_CLIENT_H_
#define SOLIBRE_TESTS_SUPPORT_SOCKET_CLIENT_H_

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "kit/unique_fd.h"
#include "socket_io.h"

namespace solibre::testing {

// The socket calls take generic address and byte types, which these helpers
// cast to and from; the tests read nothing else through them.
// NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-bounds-array-to-pointer-decay)

inline constexpr time_t kReceiveLimitSeconds = 3;

/// Connects to the socket at `path`; an invalid descriptor on failure.
inline kit::UniqueFd ConnectTo(const std::string &path) {
  kit::UniqueFd fd(::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0));
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  const std::span<char> name(address.sun_path);
  std::ranges::copy(path, name.begin());
  const auto *generic = reinterpret_cast<const sockaddr *>(&address);
  if (!fd.Valid() || ::connect(fd.Get(), generic, sizeof address) != 0) {
    return {};
  }
  // A test that waits for a reply that never comes fails; it does not hang.
  const timeval limit{.tv_sec = kReceiveLimitSeconds, .tv_usec = 0};
  ::setsockopt(fd.Get(), SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
  return fd;
}

inline constexpr std::size_t kReplyBufferSize = 512;

/// What the client received: the bytes and the descriptor, if one came.
struct ClientReply {
  std::vector<std::byte> bytes;
  std::optional<int> descriptor;
  bool closed = false;
};

inline ClientReply ReceiveReply(int fd) {
  std::array<std::byte, kReplyBufferSize> buffer{};
  iovec vector{.iov_base = buffer.data(), .iov_len = buffer.size()};
  std::array<char, CMSG_SPACE(sizeof(int))> control{};
  msghdr header{};
  header.msg_iov = &vector;
  header.msg_iovlen = 1;
  header.msg_control = control.data();
  header.msg_controllen = control.size();
  const ssize_t length = ::recvmsg(fd, &header, 0);
  ClientReply reply;
  reply.closed = length <= 0;
  if (length > 0) {
    reply.bytes.assign(buffer.begin(), std::next(buffer.begin(), length));
  }
  const cmsghdr *message = CMSG_FIRSTHDR(&header);
  if (message != nullptr && message->cmsg_type == SCM_RIGHTS) {
    int descriptor = -1;
    std::ranges::copy(
        std::span(reinterpret_cast<const std::byte *>(CMSG_DATA(message)),
                  sizeof descriptor),
        std::as_writable_bytes(std::span(&descriptor, 1)).begin());
    reply.descriptor = descriptor;
  }
  return reply;
}

/// A pipe: `read_end` shows end-of-file once every copy of `write_end` is
/// closed.
struct Pipe {
  kit::UniqueFd read_end;
  kit::UniqueFd write_end;
};

inline Pipe MakePipe() {
  std::array<int, 2> ends{-1, -1};
  if (::pipe2(ends.data(), O_CLOEXEC | O_NONBLOCK) != 0) {
    return {};
  }
  return Pipe{.read_end = kit::UniqueFd(ends[0]),
              .write_end = kit::UniqueFd(ends[1])};
}

// NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-bounds-array-to-pointer-decay)

}  // namespace solibre::testing

#endif  // SOLIBRE_TESTS_SUPPORT_SOCKET_CLIENT_H_
