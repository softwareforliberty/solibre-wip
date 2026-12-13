#include "sys/reconnect.h"

#include <sys/types.h>

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "kit/unique_fd.h"
#include "shared/transport.h"

namespace solibre::display {

namespace {

// Only the owner and the group may connect: 0660 once the umask has taken
// these away.
constexpr mode_t kReconnectUmask = 0117;

constexpr int kListenBacklog = 1;

}  // namespace

std::expected<kit::UniqueFd, int> BindReconnect(std::string_view folder,
                                                pid_t pid) {
  return ListenAt(std::string(folder) + '/' + std::to_string(pid),
                  kReconnectUmask, kListenBacklog);
}

std::expected<kit::UniqueFd, int> AcceptCore(int listener, uid_t display_uid) {
  auto accepted = AcceptPeer(listener);
  if (!accepted) {
    return std::unexpected(accepted.error());
  }
  std::optional<Peer> peer = *std::move(accepted);
  if (!peer || peer->uid != display_uid) {
    return kit::UniqueFd();
  }
  return std::move(peer->fd);
}

}  // namespace solibre::display
