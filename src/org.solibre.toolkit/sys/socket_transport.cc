#include "socket_transport.h"

#include <poll.h>

#include <cerrno>
#include <expected>
#include <string>
#include <variant>

#include "core/ports.h"
#include "protocol/app.h"
#include "shared/transport.h"

// The poll header is the one musl and glibc both have, which the include check
// does not map to the names it declares.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::toolkit::detail {
namespace {

namespace app = display::protocol::app;

// The message as a packet. A surface's descriptor is the one of its sealed
// pixels, and a set text's the one of its sealed text, which the message
// itself does not hold.
std::expected<display::Outgoing, display::EncodeError> Encoded(
    const Message &message, const SealedPixels *pixels) {
  if (const auto *surface = std::get_if<app::SetSurfaceOut>(&message)) {
    app::SetSurfaceOut with_pixels = *surface;
    if (pixels != nullptr) {
      with_pixels.pixels.fd = pixels->Descriptor();
    }
    return app::Encode(with_pixels);
  }
  if (const auto *set = std::get_if<app::SetAreaTextOut>(&message)) {
    app::SetAreaTextOut with_text = *set;
    if (pixels != nullptr) {
      with_text.text.fd = pixels->Descriptor();
    }
    return app::Encode(with_text);
  }
  return std::visit([](const auto &one) { return app::Encode(one); }, message);
}

// Waits until the socket can take a packet again, or has failed.
void WaitWritable(int socket) {
  pollfd watched{.fd = socket, .events = POLLOUT, .revents = 0};
  while (::poll(&watched, 1, -1) < 0 && errno == EINTR) {
  }
}

}  // namespace

bool SocketTransport::Send(const Message &message, const SealedPixels *pixels) {
  const auto packet = Encoded(message, pixels);
  if (!packet) {
    failure_ = "cannot encode a message: " + packet.error().problem;
    return false;
  }
  while (true) {
    const auto sent = display::Send(socket_, *packet);
    if (sent) {
      return true;
    }
    if (sent.error() != EAGAIN && sent.error() != EINTR) {
      failure_ = "cannot send: errno " + std::to_string(sent.error());
      return false;
    }
    WaitWritable(socket_);
  }
}

}  // namespace solibre::toolkit::detail
// NOLINTEND(misc-include-cleaner)
