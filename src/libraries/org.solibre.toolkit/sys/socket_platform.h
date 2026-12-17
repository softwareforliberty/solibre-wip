// The toolkit's platform over a socket to the scene worker: the connection,
// the clock, the `eventfd` wake, the memfd sealer, the memfd text and the
// `poll` wait
// (toolkit-demo R55). It holds no rule of the loop.
#ifndef SOLIBRE_TOOLKIT_SYS_SOCKET_PLATFORM_H_
#define SOLIBRE_TOOLKIT_SYS_SOCKET_PLATFORM_H_

#include <expected>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <solibre/toolkit/error.h>

#include "core/ports.h"
#include "event_fd_waker.h"
#include "file_icons.h"
#include "kit/unique_fd.h"
#include "memfd_sealer.h"
#include "memfd_text.h"
#include "socket_transport.h"
#include "steady_clock.h"

namespace solibre::toolkit::detail {

class SocketPlatform final : public Platform {
 public:
  /// A platform that owns `socket`, a connected `SOCK_SEQPACKET` socket.
  explicit SocketPlatform(kit::UniqueFd socket);

  [[nodiscard]] Transport &Out() override { return transport_; }
  [[nodiscard]] Clock &Time() override { return clock_; }
  [[nodiscard]] Waker &Wakeup() override { return waker_; }
  [[nodiscard]] PixelSealer &Sealer() override { return sealer_; }
  [[nodiscard]] IconFiles &Icons() override { return icons_; }
  [[nodiscard]] TextMemory &Text() override { return text_; }

  /// Polls the socket and the wake, with a timeout that never ends before
  /// `deadline`, then reads every whole message that came. The connection has
  /// ended when the worker closed it, when it failed, and when a packet is no
  /// message of the app interface.
  [[nodiscard]] Received Wait(std::optional<TimePoint> deadline,
                              const std::vector<int> &watched) override;

 private:
  kit::UniqueFd socket_;
  SocketTransport transport_;
  SteadyClock clock_;
  EventFdWaker waker_;
  MemfdSealer sealer_;
  MemfdText text_;
  FileIcons icons_;
};

/// A platform over a connection to the socket at `path`;
/// `Error::kNotConnected` when it cannot be made.
[[nodiscard]] std::expected<std::unique_ptr<Platform>, Error> ConnectPlatformAt(
    std::string_view path);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_SYS_SOCKET_PLATFORM_H_
