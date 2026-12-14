// The library's logic over a schema: the service's values, the edits pending
// over them and their merging, reconnecting, the change events, and what
// `Synced` means (R5, R7 to R10, R13, R15 to R18, R74, R75). It owns no
// socket and reads no clock: the engine tells it what arrived and what time
// it is. Pure; no system call.
#ifndef SOLIBRE_CONFIG_CORE_CLIENT_H_
#define SOLIBRE_CONFIG_CORE_CLIENT_H_

#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "backoff.h"
#include "protocol.h"
#include "schema.h"
#include "types.h"
#include "values.h"

namespace solibre::config {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// What an Open is for.
struct SessionOptions {
  Scope scope = Scope::kEdition;
  std::string app;
  std::string name;
  bool autosave = true;
};

/// One key an Edit gives a new value.
struct KeyChange {
  KeyId key = 0;
  Value value;
};

/// How far Open's wait has got.
enum class OpenState { kWaiting, kReady, kFailed };

/// What Open waits on (R5): the config's values arrived, or the service refused
/// it. A session that stopped (R18) is ready: the Config works locally.
struct OpenResult {
  OpenState state = OpenState::kWaiting;
  Error error;
};

/// One change event (R13): the key paths whose value in Get changed, in schema
/// order, and the service's values the event leaves.
struct ChangeEvent {
  std::vector<std::string> paths;
  Values values;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

class ClientSession {
 public:
  /// The least between two writes (R9), in milliseconds.
  static constexpr double kMergeMs = 50;
  /// The first and the longest wait before a reconnect (R16), in milliseconds.
  static constexpr double kReconnectFirstMs = 100;
  static constexpr double kReconnectCapMs = 2000;

  ClientSession(SchemaTree tree, SessionOptions options);

  /// A socket is connected: the session says `hello`.
  void Connected(double now_ms);

  /// The connection is lost, a connect failed or Open found no service: the
  /// reconnect is due after its next wait (R16).
  void Lost(double now_ms);

  /// A message from the service. False when it doesn't fit the schema (a value
  /// count, a kind or a key path unlike the keys'), when nothing was applied
  /// and the engine takes the connection as lost, with no line (R16). A value
  /// of its key's kind that fails the key's checks is held as the default.
  [[nodiscard]] bool Received(const ServiceMessage &message, double now_ms);

  /// Time has passed: a merged send that is due goes out.
  void Tick(double now_ms);

  /// Open has returned, so a later refusal is R18's.
  void OpenReturned() { open_returned_ = true; }

  /// R7, R8: applies each of `changes` that changes `Current()` and passes the
  /// key's checks, and gives the paths of those kept as they were, in schema
  /// order. An Edit that would take the values past the limit applies none.
  std::vector<std::string> Edit(std::span<const KeyChange> changes,
                                double now_ms);

  /// R10: sends every unsaved Edit, merged, and any other merged Edit, now.
  void Save(double now_ms);

  /// R12: sends the merged Edits without waiting, and closes the config.
  /// Unsaved Edits are dropped.
  void Closing(double now_ms);

  /// The values Get serves: the service's with every pending Edit over them
  /// (R17, R75).
  [[nodiscard]] const Values &Current() const { return current_; }

  /// The messages to send, in order, which this takes.
  std::vector<ClientMessage> TakeSends();

  /// The change events since the last call, in order, which this takes.
  std::vector<ChangeEvent> TakeChanges();

  /// An event's values with the Edits pending now laid over them, so a later
  /// event shows an Edit that a listener of an earlier one made.
  [[nodiscard]] Values Overlay(const ChangeEvent &event) const;

  /// When `Tick` or a reconnect is next due, if ever.
  [[nodiscard]] std::optional<double> Due() const;

  /// Whether the engine should connect now (R16).
  [[nodiscard]] bool WantsConnect(double now_ms) const;

  /// R74: holds the values the service sent on this connection and has
  /// answered every write sent, with no merged send due.
  [[nodiscard]] bool Synced() const;

  /// What Open waits on (R5).
  [[nodiscard]] OpenResult OpenOutcome() const { return outcome_; }

  /// R18: the session stopped, and sends and gets nothing more.
  [[nodiscard]] bool Stopped() const { return stopped_; }

  /// R18's line, once, when the session stopped.
  std::optional<std::string> TakeStopLine();

 private:
  enum class PendingState { kUnsaved, kMerged, kSent };

  /// An Edit the service hasn't answered. A sent one remembers its write's
  /// place in order, so the answer to an older write leaves a newer Edit.
  struct Pending {
    Value value;
    PendingState state = PendingState::kMerged;
    std::uint64_t write = 0;
  };

  enum class Awaiting { kHello, kOpen, kWrite };

  /// A request whose answer is due, and for a write its keys and values.
  struct Await {
    Awaiting kind = Awaiting::kHello;
    std::uint64_t write = 0;
    std::vector<std::pair<KeyId, Value>> keys;
  };

  void Recompute();
  void Emit(const Values &before);
  void ScheduleSend(double now_ms);
  void SendMerged(double now_ms);
  void Stop(WireRefusal refusal);
  void OnRefused(WireRefusal refusal);
  bool OnOpened(const Opened &opened, double now_ms);
  bool OnWritten(const Written &written);
  /// The keys and values of entries the service sent, each as `Served` has it;
  /// none when an entry names no key or is of the wrong kind.
  [[nodiscard]] std::optional<std::vector<std::pair<KeyId, Value>>> ServedPairs(
      const std::vector<KeyValue> &entries) const;
  /// Settles the keys of a write the service answered.
  void SettleWrite(const Await &await,
                   const std::vector<std::pair<KeyId, Value>> &rejected);
  /// Whether the values with `applied` on them stay within R8's limit.
  [[nodiscard]] bool FitsLimit(
      const std::vector<const KeyChange *> &applied) const;
  bool OnChanged(const Changed &changed);
  [[nodiscard]] bool CanSend() const { return connected_ && open_ready_; }
  [[nodiscard]] std::vector<std::string> PathsOf(std::vector<KeyId> keys) const;

  SchemaTree tree_;
  SessionOptions options_;
  Values service_;
  Values current_;
  std::map<KeyId, Pending> pending_;
  std::deque<Await> awaiting_;
  std::vector<ClientMessage> sends_;
  std::vector<ChangeEvent> changes_;
  Backoff backoff_{kReconnectFirstMs, kReconnectCapMs};
  std::optional<double> send_due_;
  std::optional<double> reconnect_at_;
  std::optional<double> last_write_ms_;
  std::optional<std::string> stop_line_;
  OpenResult outcome_;
  std::uint64_t next_write_ = 1;
  std::uint32_t handle_ = 0;
  bool connected_ = false;
  bool open_ready_ = false;
  bool open_returned_ = false;
  bool stopped_ = false;
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_CORE_CLIENT_H_
