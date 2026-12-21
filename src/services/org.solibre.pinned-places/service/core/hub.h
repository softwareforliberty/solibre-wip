// The connections of the service and what each may do: who is accepted, the
// `hello` and its deadline, the requests in the order they are read, and the
// packets each connection is owed (R5, R6, R13 to R17, R10). It owns no
// socket and reads no clock: the edge says what arrived and what time it is.
// Pure; no system call.
#ifndef SOLIBRE_PINNED_PLACES_SERVICE_CORE_HUB_H_
#define SOLIBRE_PINNED_PLACES_SERVICE_CORE_HUB_H_

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/wire.h"
#include "service/core/keeper.h"
#include "service/core/outbox.h"
#include "service/core/ports.h"

namespace solibre::pinned_places::service {

/// The connections of the service: each one's hello, requests, welcome and
/// end (R13 to R17), and the changes told to the others (R5, R6). It does no
/// I/O: the packets in and out go through the ports.
class Hub {
 public:
  /// The most connections at once (R17).
  static constexpr std::size_t kMostConnections = 64;
  /// How long a connection may take to say `hello` (R15), in milliseconds.
  static constexpr double kHelloWaitMs = 5000;

  /// `app` is the one user besides uid 0 that is served (R13).
  Hub(Keeper &keeper, Log &log, Uid app);

  /// R13, R17: whether to keep a new connection, which is closed at once when
  /// its uid isn't 0 or `app`'s, or 64 are open.
  [[nodiscard]] bool Accepted(ConnId conn, Uid uid, double now_ms);

  /// A packet from `conn` (R14, R15): a connection that breaks a rule is
  /// ended; a request is answered and, on a change, told to the others.
  void Received(ConnId conn, const Inbound &packet, double now_ms);

  /// R10: the config now holds `values`; every welcomed connection is told
  /// when the list differs.
  void StoredChanged(const std::vector<std::string> &values);

  /// R16: sends to `conn` fail for good, so nothing more is held for it.
  void SendFailed(ConnId conn);

  /// `conn` closed, or the edge closed it as ended: forgets it.
  void Closed(ConnId conn);

  /// The time is `now_ms`: a connection past its `hello` deadline is ended.
  void Tick(double now_ms);

  /// When `Tick` is next due, if ever (R22).
  [[nodiscard]] std::optional<double> NextDue() const;

  /// The connections that have been given packets since the last call, which
  /// this takes.
  std::vector<ConnId> TakeDirty();

  /// The connections to close, which this takes. A connection ended with a
  /// packet to flush first is given once the packet is popped.
  std::vector<ConnId> TakeEnded();

  /// The first packet held for `conn`, or none.
  [[nodiscard]] const Packet *Front(ConnId conn) const;

  /// Drops the first packet held for `conn`, which the edge has sent.
  void Pop(ConnId conn);

 private:
  struct Connection {
    Uid uid = 0;
    double accepted_ms = 0;
    bool welcomed = false;
    bool closing = false;
    bool send_failed = false;
    Outbox outbox;
  };

  void OnHello(ConnId conn, Connection &connection,
               const pinned_places::Hello &hello);
  void OnRequest(ConnId conn, Connection &connection,
                 const pinned_places::Request &request);
  void Tell(ConnId conn, Connection &connection, Packet packet, bool changed);
  void Announce(const List &list, std::optional<ConnId> except);
  void End(ConnId conn, std::string_view problem);

  // The keeper and the log outlive the hub, which `main.cc` makes from them.
  // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
  Keeper &keeper_;
  Log &log_;
  // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
  Uid app_;
  std::map<ConnId, Connection> connections_;
  std::vector<ConnId> dirty_;
  std::vector<ConnId> ended_;
};

}  // namespace solibre::pinned_places::service

#endif  // SOLIBRE_PINNED_PLACES_SERVICE_CORE_HUB_H_
