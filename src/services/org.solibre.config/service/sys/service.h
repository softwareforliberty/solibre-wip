// The service's event loop: the listener, each connection, the watcher and the
// one timer (R30, R46, R52, R53). It turns what the descriptors give into the
// events of the `Hub`, and what the `Hub` holds into sends.
#ifndef SOLIBRE_CONFIG_SERVICE_SYS_SERVICE_H_
#define SOLIBRE_CONFIG_SERVICE_SYS_SERVICE_H_

#include <cstdint>
#include <map>
#include <string>

#include "kit/event_loop.h"
#include "kit/unique_fd.h"
#include "service/core/configs.h"
#include "service/core/hub.h"
#include "service/core/ports.h"
#include "service/sys/watcher.h"

namespace solibre::config {

class Service {
 public:
  /// Serves on `listener`, which listens at `socket_path`. The loop, the hub,
  /// the registry, the watcher and the log outlive the service.
  Service(kit::EventLoop &loop, kit::UniqueFd listener, Hub &hub,
          Configs &configs, Watcher &watcher, Log &log,
          std::string socket_path);

  Service(const Service &) = delete;
  Service &operator=(const Service &) = delete;
  Service(Service &&) = delete;
  Service &operator=(Service &&) = delete;
  ~Service() = default;

  /// Runs until `SIGTERM`, then writes every unwritten change and removes the
  /// socket (R52). Gives the loop's status.
  int Run();

 private:
  struct Connection {
    kit::UniqueFd fd;
    /// Whether the loop is waiting for the socket to take more.
    bool writable = false;
    /// Whether a send failed for good: the peer reads no more, as a closing
    /// client doesn't (R12), but what it sent may still be unread.
    bool shut = false;
  };

  /// How sending what the hub holds for a connection went.
  struct Sent {
    /// The socket took no more.
    bool blocked = false;
    /// A send failed for good, and the connection is `shut`.
    bool failed = false;
    /// The connection was ended.
    bool ended = false;
  };

  void OnAccept();
  void OnConnection(ConnId conn, std::uint32_t events);
  /// Receives each message waiting, until none is or the connection ends.
  void Receive(ConnId conn);
  void OnWatch();
  void OnTimer();
  /// Sends what the hub holds, closes what it ended and arms the timer.
  void Settle();
  void Flush(ConnId conn);
  /// Sends what the hub holds for a connection, until the socket takes no
  /// more.
  Sent SendQueued(ConnId conn, Connection &connection);
  void Close(ConnId conn);

  // They outlive the service, which `main.cc` makes from them.
  // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
  kit::EventLoop &loop_;
  kit::UniqueFd listener_;
  Hub &hub_;
  Configs &configs_;
  Watcher &watcher_;
  Log &log_;
  // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
  std::string socket_path_;
  std::map<ConnId, Connection> connections_;
  ConnId next_ = 1;
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_SYS_SERVICE_H_
