#include "sys/server.h"

#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "core/connection.h"
#include "core/processes.h"
#include "core/seat_session.h"
#include "protocol/seat.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"
#include "sys/listener.h"
#include "sys/stop.h"

// poll.h is the header musl and glibc both have; the check wants glibc's
// <sys/poll.h>, which musl turns into a warning.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::display {

namespace {

namespace seat = protocol::seat;

// What the helper has to serve a connection with, and where it logs. None of
// it is owned: `Serve` outlives every use.
struct Ports {
  DeviceOps *devices = nullptr;
  ProcessOps *processes = nullptr;
  std::string_view devices_folder;
  const LogLine *log = nullptr;
};

std::string ReasonText(int error) {
  // The helper has one thread, so strerror's buffer is not shared.
  // NOLINTNEXTLINE(concurrency-mt-unsafe)
  return std::strerror(error);
}

SeatSession MakeSession(const Ports &ports) {
  return {*ports.devices, *ports.processes, ports.devices_folder, ReasonText};
}

// The connection, and its session.
class HelperConnection {
 public:
  HelperConnection(UniqueFd connection_fd, const Ports &ports)
      : fd_(std::move(connection_fd)), session_(MakeSession(ports)) {}

  [[nodiscard]] int Fd() const { return fd_.Get(); }
  SeatSession &Session() { return session_; }

 private:
  UniqueFd fd_;
  SeatSession session_;
};

// Sends one message of a step.
bool SendMessage(int fd, const HelperMessage &message) {
  const auto packet =
      std::visit([](const auto &sent) { return seat::Encode(sent); }, message);
  return packet && Send(fd, *packet).has_value();
}

// Prints the lines of a step and sends its messages. Gives false when the
// connection is over: the step ends it, or a reply cannot be sent.
bool Carry(int fd, const Step &step, const LogLine &log) {
  for (const std::string &line : step.lines) {
    log(line);
  }
  if (step.end) {
    return false;
  }
  return std::ranges::all_of(step.send, [fd](const HelperMessage &message) {
    return SendMessage(fd, message);
  });
}

// Reads one message and gives it to the session. False when the connection is
// over: the peer is gone, the message is rejected, or the reply cannot be
// sent. A receive that is interrupted, or finds nothing after all, leaves the
// connection as it is: ending it would end every worker and app (R13).
bool ServeMessage(HelperConnection &connection, const LogLine &log) {
  auto received = Receive(connection.Fd(), seat::kMaxSize);
  if (!received) {
    return received.error() == EINTR || received.error() == EAGAIN;
  }
  std::optional<Incoming> incoming = *std::move(received);
  if (!incoming) {
    return false;
  }
  auto message = seat::DecodeFromCore(*std::move(incoming));
  if (!message) {
    return false;
  }
  return Carry(connection.Fd(),
               connection.Session().Receive(*std::move(message)), log);
}

// Takes a connection from the listener and keeps it only if it is the
// display's and none is open. Any other is closed at once, unread. The helper
// speaks first. Gives the errno of an accept that fails for a reason that ends
// the loop; a connection that cannot be sent its `hello` is over, which the
// next round finds.
std::optional<int> AcceptOne(int listener, uid_t display_uid,
                             const Ports &ports,
                             std::optional<HelperConnection> &connection) {
  auto accepted = Accept(listener);
  if (!accepted) {
    const bool passing = accepted.error() == EINTR ||
                         accepted.error() == EAGAIN ||
                         accepted.error() == ECONNABORTED;
    return passing ? std::nullopt : std::optional(accepted.error());
  }
  if (accepted->uid == display_uid && !connection) {
    connection.emplace(std::move(accepted->fd), ports);
    if (!Carry(connection->Fd(), SeatSession::Begin(), *ports.log)) {
      // Its peer has gone already: the loop sees the end and closes it.
      ::shutdown(connection->Fd(), SHUT_RDWR);
    }
  }
  return std::nullopt;
}

// The connection is over, or the helper is told to stop, with or without a
// connection (R13). The core sees the helper gone before the processes are
// ended or any device fails; the session's actions are carried out in its
// order, and what it says is logged.
void End(std::optional<HelperConnection> &connection, const Ports &ports) {
  SeatSession idle = MakeSession(ports);
  if (connection) {
    ::shutdown(connection->Fd(), SHUT_RDWR);
  }
  SeatSession &session = connection ? connection->Session() : idle;
  for (const std::string &line : session.Finish().lines) {
    (*ports.log)(line);
  }
  connection.reset();
}

// R12: every child that has ended is reaped, and the connection hears of those
// it started. Ends the connection when an `ended` cannot be sent.
void ReapChildren(std::optional<HelperConnection> &connection,
                  const Ports &ports) {
  for (const ReapedProcess &ended : ports.processes->Reap()) {
    if (connection &&
        !Carry(connection->Fd(),
               connection->Session().Reaped(ended.pid, ended.how, ended.value),
               *ports.log)) {
      End(connection, ports);
    }
  }
}

bool Ready(const pollfd &entry, int events) {
  return (entry.revents & events) != 0;
}

// Takes what the signal descriptor holds: true when the helper is told to
// stop, once the connection has ended.
bool TakeStop(int signal_fd, std::optional<HelperConnection> &connection,
              const Ports &ports) {
  const Signals signals = TakeSignals(signal_fd);
  if (signals.terminate) {
    End(connection, ports);
  } else if (signals.child_ended) {
    ReapChildren(connection, ports);
  }
  return signals.terminate;
}

// Serves the connection's next message when it has one to give, and ends the
// connection when it is over; whether it had.
bool ServeReady(std::optional<HelperConnection> &connection,
                const pollfd &entry, const Ports &ports, const LogLine &log) {
  if (!connection || !Ready(entry, POLLIN | POLLHUP | POLLERR)) {
    return false;
  }
  if (!ServeMessage(*connection, log)) {
    End(connection, ports);
  }
  return true;
}

}  // namespace

std::expected<void, int> Serve(int listener, int signal_fd, uid_t display_uid,
                               DeviceOps &devices, ProcessOps &processes,
                               std::string_view devices_folder,
                               const LogLine &log) {
  const Ports ports{&devices, &processes, devices_folder, &log};
  std::optional<HelperConnection> connection;
  while (true) {
    std::array<pollfd, 3> fds = {
        {{signal_fd, POLLIN, 0},
         {listener, POLLIN, 0},
         {connection ? connection->Fd() : -1, POLLIN, 0}}};
    if (::poll(fds.data(), fds.size(), -1) == -1 && errno != EINTR) {
      return std::unexpected(errno);
    }
    if (Ready(fds[0], POLLIN) && TakeStop(signal_fd, connection, ports)) {
      return {};
    }
    if (ServeReady(connection, fds[2], ports, log)) {
      // The next round takes whatever the connection still has, a hang-up
      // behind this message, before it takes a new one.
      continue;
    }
    if (Ready(fds[1], POLLIN)) {
      if (const std::optional<int> error =
              AcceptOne(listener, display_uid, ports, connection)) {
        End(connection, ports);
        return std::unexpected(*error);
      }
    }
  }
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
