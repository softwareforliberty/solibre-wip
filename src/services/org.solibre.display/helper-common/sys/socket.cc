#include "helper-common/sys/socket.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "kit/unique_fd.h"
#include "shared/runtime_layout.h"
#include "shared/transport.h"

namespace solibre::display {

namespace {

constexpr int kListenBacklog = 1;
// The umask that leaves a socket its mode (R2).
constexpr mode_t kSocketUmask = 0777 & ~kSocketMode;

SocketError Failed(int error) {
  return SocketError{.kind = SocketError::Kind::kFailed, .error = error};
}

// Removes what is at `path` unless it is a folder.
std::expected<void, SocketError> Clear(const std::string &path) {
  // The helpers' imports name fstatat and no lstat: this is lstat.
  struct stat info {};
  if (::fstatat(AT_FDCWD, path.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) {
    return errno == ENOENT ? std::expected<void, SocketError>()
                           : std::unexpected(Failed(errno));
  }
  if (S_ISDIR(info.st_mode)) {
    return std::unexpected(
        SocketError{.kind = SocketError::Kind::kIsAFolder, .error = 0});
  }
  if (::unlink(path.c_str()) != 0) {
    return std::unexpected(Failed(errno));
  }
  return {};
}

}  // namespace

std::expected<kit::UniqueFd, SocketError> BindHelperSocket(
    std::string_view path) {
  if (const auto cleared = Clear(std::string(path)); !cleared) {
    return std::unexpected(cleared.error());
  }
  const mode_t before = ::umask(kSocketUmask);
  auto socket = BindAt(path, true);
  ::umask(before);
  if (!socket) {
    return std::unexpected(Failed(socket.error()));
  }
  return std::move(*socket);
}

std::expected<void, int> Listen(int socket) {
  if (::listen(socket, kListenBacklog) != 0) {
    return std::unexpected(errno);
  }
  return {};
}

}  // namespace solibre::display
