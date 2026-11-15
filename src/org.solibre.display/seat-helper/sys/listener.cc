#include "sys/listener.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "shared/unique_fd.h"

namespace solibre::display {

namespace {

constexpr int kListenBacklog = 1;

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

}  // namespace solibre::display
