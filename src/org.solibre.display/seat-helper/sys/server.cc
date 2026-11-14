#include "sys/server.h"

#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>

#include <array>
#include <cerrno>
#include <cstring>
#include <expected>
#include <optional>
#include <string_view>
#include <utility>

#include "core/connection.h"
#include "core/messages.h"
#include "shared/protocol.h"
#include "shared/unique_fd.h"
#include "sys/listener.h"

// poll.h is the header musl and glibc both have; the check wants glibc's
// <sys/poll.h>, which musl turns into a warning.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::display {

namespace {

// The connection and the devices it holds.
class HelperConnection {
 public:
  HelperConnection(UniqueFd connection_fd, DeviceOps &ops,
                   std::string_view devices_folder)
      : fd_(std::move(connection_fd)), connection_(ops, devices_folder) {}

  [[nodiscard]] int Fd() const { return fd_.Get(); }
  Connection &Conn() { return connection_; }

 private:
  UniqueFd fd_;
  Connection connection_;
};

void LogTakeBack(const TakeBackFailure &failure, const LogLine &log) {
  // The helper has one thread, so strerror's buffer is not shared.
  // NOLINTNEXTLINE(concurrency-mt-unsafe)
  log(CannotTakeBackMessage(failure.path, std::strerror(failure.error)));
}

// Takes back every device the connection holds, logging what fails.
void TakeBackAll(HelperConnection &connection, const LogLine &log) {
  for (const TakeBackFailure &failure : connection.Conn().TakeBackAll()) {
    LogTakeBack(failure, log);
  }
}

// Reads one message and answers it. Gives false when the connection is over:
// the peer is gone, the message is not a request, or the reply cannot be sent.
bool ServeMessage(HelperConnection &connection, const LogLine &log) {
  const auto incoming = Receive(connection.Fd());
  if (!incoming || incoming->closed) {
    return false;
  }
  const std::optional<Request> request =
      DecodeRequest(incoming->bytes, incoming->received);
  if (!request) {
    return false;
  }
  const Handled handled = connection.Conn().Handle(*request);
  if (handled.take_back_failure) {
    LogTakeBack(*handled.take_back_failure, log);
  }
  return Send(connection.Fd(), EncodeReply(handled.reply), handled.descriptor)
      .has_value();
}

// Takes a connection from the listener and keeps it only if it is the
// display's and none is open. Any other is closed at once, unread. Gives the
// errno of an accept that fails for a reason that ends the loop.
std::optional<int> AcceptOne(int listener, uid_t display_uid, DeviceOps &ops,
                             std::string_view devices_folder,
                             std::optional<HelperConnection> &connection) {
  auto accepted = Accept(listener);
  if (!accepted) {
    const bool passing = accepted.error() == EINTR ||
                         accepted.error() == EAGAIN ||
                         accepted.error() == ECONNABORTED;
    return passing ? std::nullopt : std::optional(accepted.error());
  }
  if (accepted->uid == display_uid && !connection) {
    connection.emplace(std::move(accepted->fd), ops, devices_folder);
  }
  return std::nullopt;
}

// The helper is told to stop. The connection is shut down first, so the core
// sees the helper gone before any of its devices fails, and then every device
// is taken back.
void Stop(std::optional<HelperConnection> &connection, const LogLine &log) {
  if (!connection) {
    return;
  }
  ::shutdown(connection->Fd(), SHUT_RDWR);
  TakeBackAll(*connection, log);
  connection.reset();
}

bool Ready(const pollfd &entry, int events) {
  return (entry.revents & events) != 0;
}

// Answers the connection's message when it has one, and takes the devices
// back and closes the connection when it is over.
void ServeConnection(std::optional<HelperConnection> &connection,
                     const pollfd &entry, const LogLine &log) {
  if (connection && Ready(entry, POLLIN | POLLHUP | POLLERR) &&
      !ServeMessage(*connection, log)) {
    TakeBackAll(*connection, log);
    connection.reset();
  }
}

}  // namespace

std::expected<void, int> Serve(int listener, int stop_fd, uid_t display_uid,
                               DeviceOps &ops, std::string_view devices_folder,
                               const LogLine &log) {
  std::optional<HelperConnection> connection;
  while (true) {
    std::array<pollfd, 3> fds = {
        {{stop_fd, POLLIN, 0},
         {listener, POLLIN, 0},
         {connection ? connection->Fd() : -1, POLLIN, 0}}};
    if (::poll(fds.data(), fds.size(), -1) == -1 && errno != EINTR) {
      return std::unexpected(errno);
    }
    if (Ready(fds[0], POLLIN)) {
      Stop(connection, log);
      return {};
    }
    ServeConnection(connection, fds[2], log);
    if (Ready(fds[1], POLLIN)) {
      if (const std::optional<int> error = AcceptOne(
              listener, display_uid, ops, devices_folder, connection)) {
        Stop(connection, log);
        return std::unexpected(*error);
      }
    }
  }
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
