#include "helper-common/sys/serve.h"

#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "helper-common/sys/signals.h"
#include "kit/unique_fd.h"
#include "shared/transport.h"

// poll.h is the header musl and glibc both have; the check wants glibc's
// <sys/poll.h>, which musl turns into a warning.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::display {

namespace {

using Result = std::expected<void, ServeEnd>;

// The largest packet either interface carries (the schemas' `max-size`).
constexpr std::size_t kMaxPacket = 512;

// The place of each descriptor the loop polls before the service's own.
constexpr std::size_t kStop = 0;
constexpr std::size_t kListener = 1;
constexpr std::size_t kConnection = 2;
constexpr std::size_t kOwnDescriptors = 3;

bool Ready(const pollfd &entry, int events) {
  return (entry.revents & events) != 0;
}

Result Over(ServeEnd::Kind kind, int error = 0) {
  return std::unexpected(ServeEnd{.kind = kind, .error = error});
}

class Loop {
 public:
  Loop(Service &service, const LogLine &log) : service_(&service), log_(&log) {}

  // One round of the loop: waits for something to serve, and serves it. Gives
  // what `Serve` returns when the round ends the loop, and nothing otherwise.
  std::optional<Result> Round(int listener, int term_fd, uid_t display_uid) {
    std::vector<pollfd> fds = Descriptors(listener, term_fd);
    if (::poll(fds.data(), fds.size(), -1) == -1 && errno != EINTR) {
      return Over(ServeEnd::Kind::kFailed, errno);
    }
    if (Ready(fds[kStop], POLLIN) && TakeStop(term_fd)) {
      Stop();
      return fatal_ ? Over(ServeEnd::Kind::kFatal) : Result();
    }
    if (Open() && Ready(fds[kConnection], POLLIN | POLLHUP | POLLERR)) {
      ServeMessage();
    }
    ServeWatched(fds);
    if (const std::optional<int> error =
            AcceptOne(fds[kListener], listener, display_uid)) {
      return Over(ServeEnd::Kind::kFailed, *error);
    }
    return Ended();
  }

 private:
  [[nodiscard]] bool Open() const { return fd_.Valid(); }

  // What the loop returns when a reaction was fatal, and nothing otherwise.
  [[nodiscard]] std::optional<Result> Ended() const {
    return fatal_ ? std::optional<Result>(Over(ServeEnd::Kind::kFatal))
                  : std::nullopt;
  }

  // The descriptors to poll: the stop, the listener, the connection when one
  // is open, and the service's own.
  [[nodiscard]] std::vector<pollfd> Descriptors(int listener,
                                                int term_fd) const {
    std::vector<pollfd> fds = {
        {.fd = term_fd, .events = POLLIN, .revents = 0},
        {.fd = listener, .events = POLLIN, .revents = 0},
        {.fd = Open() ? fd_.Get() : -1, .events = POLLIN, .revents = 0}};
    for (const int watched : service_->Watched()) {
      fds.push_back({.fd = watched, .events = POLLIN, .revents = 0});
    }
    return fds;
  }

  // Prints a reaction's lines and sends its packets. False when the
  // connection is over: the reaction ends it, or a packet cannot be sent. With
  // no connection open, the packets have nowhere to go.
  bool Carry(const Reaction &reaction) {
    for (const std::string &line : reaction.lines) {
      (*log_)(line);
    }
    if (reaction.fatal) {
      fatal_ = true;
      return false;
    }
    if (reaction.end) {
      return false;
    }
    if (!Open()) {
      return true;
    }
    const bool sent =
        std::ranges::all_of(reaction.send, [this](const Outgoing &packet) {
          return Send(fd_.Get(), packet).has_value();
        });
    service_->Delivered(sent);
    return sent;
  }

  // The connection is over: the service acts, and the socket closes.
  void End() {
    if (Open()) {
      ::shutdown(fd_.Get(), SHUT_RDWR);
    }
    for (const std::string &line : service_->Ended()) {
      (*log_)(line);
    }
    fd_.Reset();
  }

  // Carries a reaction, and ends the connection when it is over, unless the
  // reaction was fatal: the helper ends with nothing taken back.
  void CarryOrEnd(const Reaction &reaction) {
    if (!Carry(reaction) && !fatal_) {
      End();
    }
  }

  // The helper is told to stop.
  void Stop() {
    if (Open()) {
      static_cast<void>(Carry(service_->Stopping()));
    }
    if (!fatal_) {
      End();
    }
  }

  // Takes one packet; ends the connection when it is over.
  void ServeMessage() {
    auto received = Receive(fd_.Get(), kMaxPacket);
    if (!received) {
      if (received.error() != EINTR && received.error() != EAGAIN) {
        End();
      }
      return;
    }
    std::optional<Incoming> incoming = *std::move(received);
    if (!incoming) {
      End();
      return;
    }
    CarryOrEnd(service_->Receive(std::move(*incoming)));
  }

  // Gives each of the service's descriptors that is readable to it.
  void ServeWatched(const std::vector<pollfd> &fds) {
    for (std::size_t index = kOwnDescriptors; index < fds.size(); ++index) {
      if (fatal_ || !Ready(fds[index], POLLIN)) {
        continue;
      }
      if (!Carry(service_->OnWatched(fds[index].fd)) && Open() && !fatal_) {
        End();
      }
    }
  }

  // Keeps a connection from the display's uid when one waits, the helper goes
  // on and none is open. The errno of an accept that fails.
  std::optional<int> AcceptOne(const pollfd &entry, int listener,
                               uid_t display_uid) {
    if (fatal_ || !Ready(entry, POLLIN)) {
      return std::nullopt;
    }
    auto accepted = AcceptPeer(listener);
    if (!accepted) {
      return accepted.error();
    }
    std::optional<Peer> peer = *std::move(accepted);
    if (peer && peer->uid == display_uid && !Open()) {
      fd_ = std::move(peer->fd);
      CarryOrEnd(service_->Hello());
    }
    return std::nullopt;
  }

  Service *service_;
  const LogLine *log_;
  kit::UniqueFd fd_;
  bool fatal_ = false;
};

}  // namespace

Result Serve(int listener, int term_fd, uid_t display_uid, Service &service,
             const LogLine &log) {
  Loop loop(service, log);
  while (true) {
    if (const std::optional<Result> ended =
            loop.Round(listener, term_fd, display_uid)) {
      return *ended;
    }
  }
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
