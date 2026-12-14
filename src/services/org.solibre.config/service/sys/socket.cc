#include "service/sys/socket.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <utility>

#include "kit/seqpacket.h"
#include "kit/unique_fd.h"
#include "service/core/messages.h"
#include "service/core/ports.h"
#include "service/sys/tree.h"

namespace solibre::config {

namespace {

// The socket is for every caller: each is checked by its uid (R42).
constexpr mode_t kSocketMode = 0666;
// Connections kept waiting for an accept: as many as the service takes at all
// (R48), so that clients starting together aren't taken for no service (R5).
constexpr int kBacklog = 128;

// Clears what is at `name` in `folder`: a non-folder is removed, and a folder
// moved aside. The errno when it can't.
std::expected<void, int> ClearPath(int folder, const std::string &name,
                                   const std::string &path, Log &log) {
  struct stat info {};
  if (::fstatat(folder, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) {
    return {};
  }
  if (S_ISDIR(info.st_mode)) {
    const auto moved = MoveAsideEntry(folder, name);
    if (!moved.has_value()) {
      return std::unexpected(moved.error());
    }
    log.Line(messages::NotA(path, "socket", *moved));
  } else if (::unlinkat(folder, name.c_str(), 0) != 0) {
    return std::unexpected(errno);
  }
  return {};
}

std::expected<kit::UniqueFd, int> Listening(const std::string &path) {
  auto bound = kit::Bind(path, kSocketMode, std::nullopt);
  if (!bound.has_value()) {
    return std::unexpected(bound.error());
  }
  if (auto listening = kit::Listen(bound->Get(), kBacklog);
      !listening.has_value()) {
    return std::unexpected(listening.error());
  }
  return std::move(*bound);
}

}  // namespace

std::expected<kit::UniqueFd, int> OpenSocket(const std::string &path,
                                             Log &log) {
  const std::size_t slash = path.rfind('/');
  const std::string parent = path.substr(0, slash);
  const std::string name = path.substr(slash + 1);
  auto folder = OpenFolder(AT_FDCWD, parent);
  auto cleared = folder.has_value() ? ClearPath(folder->Get(), name, path, log)
                                    : std::unexpected(folder.error());
  auto socket =
      cleared.has_value() ? Listening(path) : std::unexpected(cleared.error());
  if (!socket.has_value()) {
    log.Line(messages::CannotCreate(path, socket.error()));
  }
  return socket;
}

}  // namespace solibre::config
