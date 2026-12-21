// The client library's logic over a conversation with the service: the list
// shown, the requests not yet answered, what a reconnect and a change event
// are, and what `Synced` means (R27 to R29, R31 to R34). It owns no socket and
// reads no clock: the engine tells it what arrived and what time it is. Pure;
// no system call.
#ifndef SOLIBRE_PINNED_PLACES_CORE_CLIENT_SESSION_H_
#define SOLIBRE_PINNED_PLACES_CORE_CLIENT_SESSION_H_

#include <cstdint>
#include <deque>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/backoff.h"
#include "core/pin_list.h"
#include "core/pin_types.h"
#include "core/wire.h"

namespace solibre::pinned_places {

/// Why a connection is lost.
enum class Loss : std::uint8_t {
  /// The service can't be reached: its socket is missing or refuses, or the
  /// connection ended (R32).
  kUnreachable,
  /// A message of the service doesn't decode (R34): no line.
  kBadMessage,
};

/// A client's conversation with the service (R27 to R34): the list it holds,
/// the requests sent and not yet answered, and what each message from the
/// service does to them. It does no I/O.
class ClientSession {
 public:
  /// The first and the longest wait before a reconnect (R32), in
  /// milliseconds.
  static constexpr double kReconnectFirstMs = 100;
  static constexpr double kReconnectCapMs = 2000;

  /// `lead` begins the line of R32.
  explicit ClientSession(std::string_view lead);

  /// R28: applies `request` to `Pinned()` and holds it for the service.
  /// Gives whether `Pinned()` changed, or the refusal, in which case nothing
  /// is held or sent.
  [[nodiscard]] std::expected<bool, Refusal> Request(
      const pinned_places::Request &request, double now_ms);

  /// A socket is connected: the session says `hello`.
  void Connected(double now_ms);

  /// A message from the service (R33). False when it doesn't fit the
  /// conversation, such as an answer to nothing asked: the session counts the
  /// connection lost (R34) and the engine closes it.
  [[nodiscard]] bool Received(const ServiceEvent &event, double now_ms);

  /// The connection is lost, a connect failed or none was tried: the
  /// reconnect is due after its next wait (R32, R34).
  void Lost(double now_ms, Loss loss);

  /// R27: the list last received on the current connection, or the last one
  /// held, with each unanswered request applied in order.
  [[nodiscard]] const List &Pinned() const { return shown_; }

  /// The packets to send, in order, which this takes.
  std::vector<Packet> TakeSends();

  /// R29: the new list when `Pinned()` changed other than by `Request`, since
  /// the last call, which this takes.
  std::optional<List> TakeChange();

  /// R32's line, with its newline, the first time the service is unreachable
  /// and never again, which this takes.
  std::optional<std::string> TakeLine();

  /// Whether the engine should connect now.
  [[nodiscard]] bool WantsConnect(double now_ms) const;

  /// When a reconnect is next due, if it waits.
  [[nodiscard]] std::optional<double> Due() const;

  /// R31: holds a list received on this connection and every request sent is
  /// answered.
  [[nodiscard]] bool Synced() const;

 private:
  bool Accept(const Welcome &welcome);
  bool Accept(const Answer &answer);
  bool Accept(const Changed &changed);
  // NOLINTNEXTLINE(readability-convert-member-functions-to-static)
  bool Accept(const VersionRefused &refused);
  void Show(bool own_change);
  void Send(const Packet &packet);

  std::string lead_;
  Backoff backoff_;
  List base_;
  List shown_;
  List reported_;
  std::deque<pinned_places::Request> unanswered_;
  std::vector<Packet> sends_;
  std::optional<List> change_;
  std::optional<std::string> line_;
  bool line_given_ = false;
  bool connected_ = false;
  bool welcomed_ = false;
  double next_connect_ms_ = 0;
};

}  // namespace solibre::pinned_places

#endif  // SOLIBRE_PINNED_PLACES_CORE_CLIENT_SESSION_H_
