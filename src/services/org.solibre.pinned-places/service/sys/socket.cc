#include "service/sys/socket.h"

#include <fcntl.h>
#include <solibre/paths.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <expected>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

#include "kit/seqpacket.h"
#include "kit/unique_fd.h"
#include "service/core/messages.h"
#include "service/core/ports.h"

namespace solibre::pinned_places::service {

namespace {

// The socket is for every caller: each is checked by its uid (R13).
constexpr mode_t kSocketMode = 0666;
// Connections kept waiting for an accept: as many as the service takes.
constexpr int kBacklog = 64;
constexpr std::size_t kPathBytes = 256;

// Removes what is at `name` in `folder`, if anything: a folder is refused by
// `unlinkat` with `EISDIR`, which is the failure R12 wants.
std::expected<void, int> ClearPath(int folder, const std::string &name) {
  struct stat info {};
  if (::fstatat(folder, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) {
    return {};
  }
  if (::unlinkat(folder, name.c_str(), 0) != 0) {
    return std::unexpected(errno);
  }
  return {};
}

// jscpd:ignore-start (a counterpart of the config service's, each bundle
// keeping its own)
std::expected<kit::UniqueFd, int> Bound(const std::string &path) {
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
// jscpd:ignore-end

std::expected<Listening, int> Make(const std::string &path) {
  const std::size_t slash = path.rfind('/');
  const std::string parent = path.substr(0, slash);
  Listening made;
  made.name = path.substr(slash + 1);
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const int folder = ::open(parent.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC);
  made.folder.Reset(folder);
  if (!made.folder.Valid()) {
    return std::unexpected(errno);
  }
  if (auto cleared = ClearPath(made.folder.Get(), made.name);
      !cleared.has_value()) {
    return std::unexpected(cleared.error());
  }
  auto listener = Bound(path);
  if (!listener.has_value()) {
    return std::unexpected(listener.error());
  }
  made.listener = std::move(*listener);
  return made;
}

}  // namespace

std::string OwnSocketPath() {
  std::array<char, kPathBytes> path{};
  // The format is the generated header's literal; snprintf is variadic.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  std::snprintf(path.data(), path.size(),  // Flawfinder: ignore
                SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE_BUNDLE_SOCKET_FMT,
                SOLIBRE_PINNED_PLACES_BUNDLE);
  return path.data();
}

std::expected<Listening, int> OpenSocket(const std::string &path, Log &log) {
  auto made = Make(path);
  if (!made.has_value()) {
    log.Line(messages::CannotCreate(
        path, std::generic_category().message(made.error())));
  }
  return made;
}

}  // namespace solibre::pinned_places::service
