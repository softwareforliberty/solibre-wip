// The library's logic over a schema: the server's values, the edits pending
// over them and their merging, and what `Synced` means (R7 to R10, R74, R75).
// It owns no socket and reads no clock: the engine tells it what arrived and
// what time it is. Pure; no system call.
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

// NOLINTEND(misc-non-private-member-variables-in-classes)

class ClientSession {
 public:
  /// The least between two writes (R9), in milliseconds.
  static constexpr double kMergeMs = 50;

  ClientSession(SchemaTree tree, SessionOptions options);

  /// A socket is connected: the session says `hello`.
  void Connected(double now_ms);

  /// A message from the server. False when it doesn't fit the session.
  [[nodiscard]] bool Received(const ServerMessage &message, double now_ms);

  /// Time has passed: a merged send that is due goes out.
  void Tick(double now_ms);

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

  /// The values Get serves: the server's with every pending Edit over them
  /// (R17, R75).
  [[nodiscard]] const Values &Current() const { return current_; }

  /// The messages to send, in order, which this takes.
  std::vector<ClientMessage> TakeSends();

  /// When `Tick` next has something to do (R9), if ever.
  [[nodiscard]] std::optional<double> Due() const { return send_due_; }

  /// R74: holds the values the server sent on this connection and has
  /// answered every write sent, with no merged send due.
  [[nodiscard]] bool Synced() const;

 private:
  enum class PendingState { kUnsaved, kMerged, kSent };

  /// An Edit the server hasn't answered. A sent one remembers its write's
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
  void ScheduleSend(double now_ms);
  void SendMerged(double now_ms);
  void OnOpened(const Opened &opened, double now_ms);
  void OnWritten(const Written &written);
  void OnChanged(const Changed &changed);
  [[nodiscard]] bool CanSend() const { return connected_ && open_ready_; }
  [[nodiscard]] std::vector<std::string> PathsOf(std::vector<KeyId> keys) const;

  SchemaTree tree_;
  SessionOptions options_;
  Values server_;
  Values current_;
  std::map<KeyId, Pending> pending_;
  std::deque<Await> awaiting_;
  std::vector<ClientMessage> sends_;
  std::optional<double> send_due_;
  std::optional<double> last_write_ms_;
  std::uint64_t next_write_ = 1;
  std::uint32_t handle_ = 0;
  bool connected_ = false;
  bool open_ready_ = false;
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_CORE_CLIENT_H_
