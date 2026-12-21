// The service's event loop: the config's descriptor, the listener, each
// connection and the one timer (R11, R12, R21, R22). It turns what the
// descriptors give into the events of the `Hub`, and what the `Hub` holds into
// sends.
#ifndef SOLIBRE_PINNED_PLACES_SERVICE_SYS_SERVICE_H_
#define SOLIBRE_PINNED_PLACES_SERVICE_SYS_SERVICE_H_

#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <string>

#include "kit/event_loop.h"
#include "kit/unique_fd.h"
#include "service/core/hub.h"
#include "service/core/keeper.h"
#include "service/core/ports.h"
#include "service/sys/socket.h"
#include "service/sys/stored_list.h"

namespace solibre::pinned_places::service {

/// The service's run (R11, R12, R20, R21): waits for the config, makes the
/// socket, enters the sandbox, and serves until `SIGTERM`.
class Service {
 public:
  /// Enters the sandbox: the errno on a failure. `main.cc` gives the real
  /// one, and the integration test one that enters nothing.
  using EnterSandbox = std::function<std::expected<void, int>()>;

  /// Serves on the socket at `socket_path`, once the config is synced. The
  /// loop, the hub, the keeper, the config list and the log outlive the
  /// service.
  Service(kit::EventLoop &loop, Hub &hub, Keeper &keeper, StoredList &config,
          // jscpd:ignore-start (a counterpart of the config service's, each
          // bundle keeping its own)
          Log &log, std::string socket_path, EnterSandbox enter_sandbox);

  Service(const Service &) = delete;
  Service &operator=(const Service &) = delete;
  Service(Service &&) = delete;
  Service &operator=(Service &&) = delete;
  ~Service() = default;
  // jscpd:ignore-end

  /// Runs until `SIGTERM`, then waits for the config to be synced for a
  /// second, removes the socket and gives 0 (R21); 1 for a fatal error.
  int Run();

 private:
  struct Connection {
    kit::UniqueFd fd;
    /// Whether the loop is waiting for the socket to take more.
    bool writable = false;
    /// Whether a send failed for good: the peer reads no more, but what it
    /// sent may still be unread (R16).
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

  void OnConfig();
  /// R11, R12, R20: the socket, the sandbox, then the listener.
  void Start();
  void Fail(const std::string &what, int error);
  void OnAccept();
  void OnConnection(ConnId conn, std::uint32_t events);
  void Receive(ConnId conn);
  void OnTimer();
  void Settle();
  void Flush(ConnId conn);
  Sent SendQueued(ConnId conn, Connection &connection);
  void Close(ConnId conn);

  // They outlive the service, which `main.cc` makes from them.
  // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
  kit::EventLoop &loop_;
  Hub &hub_;
  Keeper &keeper_;
  StoredList &config_;
  Log &log_;
  // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
  std::string socket_path_;
  EnterSandbox enter_sandbox_;
  Listening listening_;
  bool started_ = false;
  std::map<ConnId, Connection> connections_;
  ConnId next_ = 1;
};

}  // namespace solibre::pinned_places::service

#endif  // SOLIBRE_PINNED_PLACES_SERVICE_SYS_SERVICE_H_
