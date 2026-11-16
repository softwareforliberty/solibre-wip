#include "sys/reconnect.h"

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

// Only the owner and the group may connect: 0660 once the umask has taken
// these away.
constexpr mode_t kReconnectUmask = 0117;

constexpr int kListenBacklog = 1;

// Restores the umask when it goes out of scope.
class UmaskScope {
 public:
  explicit UmaskScope(mode_t mask) : previous_(::umask(mask)) {}
  ~UmaskScope() { ::umask(previous_); }
  UmaskScope(const UmaskScope &) = delete;
  UmaskScope &operator=(const UmaskScope &) = delete;
  UmaskScope(UmaskScope &&) = delete;
  UmaskScope &operator=(UmaskScope &&) = delete;

 private:
  mode_t previous_;
};

}  // namespace

std::expected<UniqueFd, int> BindReconnect(std::string_view folder, pid_t pid) {
  const std::string path = std::string(folder) + '/' + std::to_string(pid);
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  if (path.size() >= sizeof address.sun_path) {
    return std::unexpected(ENAMETOOLONG);
  }
  const std::span<char> name(address.sun_path);
  std::ranges::copy(path, name.begin());
  UniqueFd socket(
      ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
  if (!socket.Valid()) {
    return std::unexpected(errno);
  }
  if (::unlink(path.c_str()) != 0 && errno != ENOENT) {
    return std::unexpected(errno);
  }
  const UmaskScope scope(kReconnectUmask);
  // bind takes the generic address type.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto *generic = reinterpret_cast<const sockaddr *>(&address);
  if (::bind(socket.Get(), generic, sizeof address) != 0 ||
      ::listen(socket.Get(), kListenBacklog) != 0) {
    return std::unexpected(errno);
  }
  return socket;
}

std::expected<UniqueFd, int> AcceptCore(int listener, uid_t display_uid) {
  UniqueFd fd(::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC));
  if (!fd.Valid()) {
    const int error = errno;
    if (error == EAGAIN || error == EINTR || error == ECONNABORTED) {
      return UniqueFd();
    }
    return std::unexpected(error);
  }
  ucred peer{};
  socklen_t size = sizeof peer;
  // SO_PEERCRED is defined by the socket headers behind <sys/socket.h>.
  // NOLINTNEXTLINE(misc-include-cleaner)
  if (::getsockopt(fd.Get(), SOL_SOCKET, SO_PEERCRED, &peer, &size) != 0) {
    return std::unexpected(errno);
  }
  return peer.uid == display_uid ? std::move(fd) : UniqueFd();
}

}  // namespace solibre::display
