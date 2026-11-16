// The test client's connection to its worker (R49): connecting to the app
// socket, and sending and receiving messages, waiting where the socket isn't
// ready, since the client has nothing else to do.
#ifndef SOLIBRE_DISPLAY_TEST_CLIENT_SYS_CONNECTION_H_
#define SOLIBRE_DISPLAY_TEST_CLIENT_SYS_CONNECTION_H_

#include <expected>
#include <optional>
#include <string>
#include <string_view>

#include "protocol/app.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"

namespace solibre::display {

/// A connection to the socket at `path`, or the errno.
[[nodiscard]] std::expected<UniqueFd, int> ConnectTo(std::string_view path);

/// Sends one packet, waiting while the worker's queue is full; false when the
/// connection has ended.
[[nodiscard]] bool SendPacket(int fd, const Outgoing &packet);

/// The worker's next message, waiting for it. Empty when the connection has
/// ended; the problem when a packet is not a message of the app interface.
[[nodiscard]] std::expected<std::optional<protocol::app::FromWorker>,
                            std::string>
NextMessage(int fd);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TEST_CLIENT_SYS_CONNECTION_H_
