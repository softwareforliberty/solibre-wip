#include "sys/app_socket.h"

#include <sys/types.h>

#include <expected>
#include <optional>
#include <string>
#include <utility>

#include "kit/unique_fd.h"
#include "shared/transport.h"

namespace solibre::display {

namespace {

// Only the owner and the group may connect: 0660 once the umask has taken
// these away.
constexpr mode_t kAppSocketUmask = 0117;

// R17 holds fewer than 16 connections; a few more may wait to be refused.
constexpr int kListenBacklog = 16;

}  // namespace

std::expected<kit::UniqueFd, int> BindAppSocket(const std::string &path) {
  return ListenAt(path, kAppSocketUmask, kListenBacklog);
}

std::expected<std::optional<AppConnection>, int> AcceptApp(int listener,
                                                           uid_t app_uid) {
  auto accepted = AcceptPeer(listener);
  if (!accepted) {
    return std::unexpected(accepted.error());
  }
  std::optional<AppConnection> peer = *std::move(accepted);
  if (peer && peer->uid != app_uid) {
    return std::nullopt;
  }
  return peer;
}

}  // namespace solibre::display
