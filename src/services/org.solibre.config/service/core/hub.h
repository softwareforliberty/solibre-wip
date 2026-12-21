// The service's one place for connections: decoding and answering each message,
// access, handles and limits (R42 to R48). The only place a problem becomes a
// refusal or the end of a connection. Pure; no system call.
#ifndef SOLIBRE_CONFIG_SERVICE_CORE_HUB_H_
#define SOLIBRE_CONFIG_SERVICE_CORE_HUB_H_

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "access.h"
#include "configs.h"
#include "core/protocol.h"
#include "outbox.h"
#include "ports.h"

namespace solibre::config {

/// A connection, as the edge numbers them.
using ConnId = std::uint32_t;

class Hub {
 public:
  /// The limits of the spec's Limits table.
  static constexpr std::size_t kMaxConnections = 128;
  /// What `app` and the uids Access gives no app id may hold between them, so
  /// that root, `display` and `pinned-places` keep the rest.
  static constexpr std::size_t kMaxLimitedConnections = 96;
  static constexpr std::size_t kConfigsPerConnection = 16;
  static constexpr int kWritesPerSecond = 1000;
  static constexpr double kHelloWaitMs = 5000;

  Hub(Configs &configs, AccessPolicy policy, Log &log)
      : configs_(configs), policy_(std::move(policy)), log_(log) {}

  /// A connection was accepted, with the uid the kernel gave it. False when it
  /// is past a connection limit, and the edge closes it at once.
  [[nodiscard]] bool Accepted(ConnId conn, Uid uid, double now);
  void Received(ConnId conn, const Packet &packet, double now);
  /// The peer hung up.
  void HungUp(ConnId conn, double now);
  /// The edge sent what it could to the connection, so R46's limits are
  /// checked on what is still held.
  void Flushed(ConnId conn, double now);
  /// The edge closed a connection the hub ended.
  void Closed(ConnId conn);
  /// R30: a watched path of `address` changed.
  void FileChanged(const Address &address, double now);
  /// Does what is due: hello deadlines, writes and reloads.
  void Tick(double now);

  /// The first message held for a connection, or none; `Pop` removes it once
  /// the edge sent it.
  [[nodiscard]] std::optional<std::span<const std::byte>> Front(
      ConnId conn) const;
  void Pop(ConnId conn);
  /// The connections with something new to send, and those the edge is to
  /// close; each is given once.
  [[nodiscard]] std::set<ConnId> TakeDirty();
  [[nodiscard]] std::vector<ConnId> TakeEnded();
  /// When `Tick` has something to do, if ever (R53).
  [[nodiscard]] std::optional<double> NextDue() const;

  /// How many connections are held, for the tests.
  [[nodiscard]] std::size_t ConnectionCount() const { return conns_.size(); }

 private:
  struct Conn {
    Uid uid = 0;
    CapClass cap_class = CapClass::kOther;
    bool hello = false;
    bool ended = false;
    /// Whether the last send left messages the connection couldn't take.
    bool blocked = false;
    /// What the client's `hello` named, and only once it was one.
    std::string app;
    double hello_due = 0;
    std::uint32_t next_handle = 1;
    double window_start = 0;
    int writes = 0;
    Outbox out;
  };

  void Dispatch(ConnId id, Conn &conn, const ClientMessage &message,
                double now);
  void OnHello(ConnId id, Conn &conn, const Hello &hello, double now);
  void OnOpen(ConnId id, Conn &conn, const Open &open, double now);
  void OnWrite(ConnId id, Conn &conn, const Write &write, double now);
  void OnClose(ConnId id, Conn &conn, const Close &close, double now);
  /// Sends `refused`.
  void Refuse(ConnId id, Conn &conn, WireRefusal refusal, double now);
  /// Refuses a `hello`, which ends the connection.
  void RefuseHello(ConnId id, Conn &conn, const std::string &app,
                   WireRefusal refusal, double now);
  /// Ends the connection with a logged problem; its configs are closed.
  void End(ConnId id, const std::string &problem, double now);
  /// Ends the connection, once: its configs are closed (R21).
  void MarkEnded(ConnId id, Conn &conn, double now);
  /// Holds each notice for the connections it names, then checks their limits.
  void Deliver(const std::vector<Notice> &notices, double now);
  /// Holds a reply, which ends the connection once it holds too much (R46).
  void Push(ConnId id, Conn &conn, const ServiceMessage &message, double now);
  /// Ends the connection when it holds more than R46 allows.
  void EndIfOverfull(ConnId id, const Conn &conn, double now);
  [[nodiscard]] std::size_t LimitedCount() const;

  // The registry and the log outlive the hub, which `main.cc` makes from them.
  // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
  Configs &configs_;
  AccessPolicy policy_;
  Log &log_;
  // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
  std::map<ConnId, Conn> conns_;
  std::set<ConnId> dirty_;
  std::vector<ConnId> ended_;
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_CORE_HUB_H_
