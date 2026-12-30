// A listening socket that stands for a helper's, in the test's scratch folder:
// the far end of a `HelperLink`'s try. The test plays the helper from its own
// thread, taking the connection the link made and sending what a helper sends.
#ifndef SOLIBRE_DISPLAY_TESTS_LISTENING_HELPER_H_
#define SOLIBRE_DISPLAY_TESTS_LISTENING_HELPER_H_

#include <dirent.h>
#include <poll.h>
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>

#include "../../../../../../tests/support/check.h"
#include "kit/unique_fd.h"
#include "protocol/devices.h"
#include "shared/transport.h"

namespace solibre::display {

/// A listening `SOCK_SEQPACKET` socket at `<folder>/<name>`, which a test
/// accepts connections from; the backlog is `backlog`.
class ListeningHelper {
 public:
  /// How long `Accept` waits when it is not told.
  static constexpr int kAcceptWaitMillis = 1000;

  ListeningHelper(const std::string &folder, const std::string &name,
                  int backlog)
      : path_(folder + "/" + name) {
    auto listener = ListenAt(path_, 0, backlog);
    CHECK(listener.has_value());
    if (listener) {
      listener_ = *std::move(listener);
    }
  }

  [[nodiscard]] const std::string &Path() const { return path_; }

  /// The connection that waits, waiting up to `wait_millis` for it.
  [[nodiscard]] kit::UniqueFd Accept(
      int wait_millis = kAcceptWaitMillis) const {
    pollfd waiting{.fd = listener_.Get(), .events = POLLIN, .revents = 0};
    ::poll(&waiting, 1, wait_millis);
    auto accepted = AcceptPeer(listener_.Get());
    CHECK(accepted.has_value());
    if (!accepted) {
      return {};
    }
    std::optional<Peer> peer = *std::move(accepted);
    CHECK(peer.has_value());
    if (!peer) {
      return {};
    }
    return std::move(peer->fd);
  }

 private:
  std::string path_;
  kit::UniqueFd listener_;
};

/// The packet of the devices interface's `hello`.
inline Outgoing HelloPacket(std::uint16_t min, std::uint16_t max) {
  auto packet = protocol::devices::Encode(
      protocol::devices::Hello{.min_version = min, .max_version = max});
  CHECK(packet.has_value());
  return packet ? *std::move(packet) : Outgoing{};
}

/// The packet of the devices interface's `stopping`.
inline Outgoing StoppingPacket() {
  auto packet = protocol::devices::Encode(protocol::devices::Stopping{});
  CHECK(packet.has_value());
  return packet ? *std::move(packet) : Outgoing{};
}

/// Whether `fd` becomes readable within `wait_millis`.
inline bool PollReadable(int fd, int wait_millis) {
  pollfd waiting{.fd = fd, .events = POLLIN, .revents = 0};
  return ::poll(&waiting, 1, wait_millis) > 0;
}

/// How many descriptors this process holds open, for the tests that show a
/// failed try leaves none.
inline std::size_t OpenDescriptorCount() {
  std::size_t count = 0;
  if (DIR *folder = ::opendir("/proc/self/fd")) {
    while (::readdir(folder) != nullptr) {
      ++count;
    }
    ::closedir(folder);
  }
  return count;
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_LISTENING_HELPER_H_
