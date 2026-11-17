#include "sys/listener.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <cerrno>
#include <expected>
#include <string>
#include <string_view>

#include "shared/transport.h"
#include "shared/unique_fd.h"

namespace solibre::display {

namespace {

constexpr int kListenBacklog = 1;

}  // namespace

std::expected<UniqueFd, int> Bind(std::string_view path, mode_t mode,
                                  gid_t group) {
  auto socket = BindAt(path, false);
  if (!socket) {
    return socket;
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

}  // namespace solibre::display
