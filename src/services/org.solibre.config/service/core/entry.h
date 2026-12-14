// One config the service holds: its schema, the clients that have it open, its
// document, its values and the changes clients wrote that aren't on disk yet.
// It owns its state, its due times and its backoffs, and decides when to load
// and write itself (R21, R25, R30, R31, R38 to R41). Pure; no system call.
#ifndef SOLIBRE_CONFIG_SERVICE_CORE_ENTRY_H_
#define SOLIBRE_CONFIG_SERVICE_CORE_ENTRY_H_

#include <kdl.h>

#include <compare>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/backoff.h"
#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"
#include "document.h"
#include "layout.h"
#include "load.h"
#include "ports.h"

namespace solibre::config {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// One open config of one connection.
struct ClientRef {
  std::uint32_t conn = 0;
  std::uint32_t handle = 0;

  auto operator<=>(const ClientRef &) const = default;
};

/// A key path and a value, the registry's own form of what a write and a
/// change event carry.
struct PathValue {
  std::string path;
  Value value;

  bool operator==(const PathValue &) const = default;
};

/// A `changed` message to send: the keys that changed, with their values.
struct Notice {
  ClientRef to;
  std::vector<PathValue> changed;
};

/// Why a write is refused whole (R39, R48).
enum class WriteProblem : std::uint8_t {
  /// The values would pass the limit on a config's encoded values.
  kValuesTooLarge,
  /// A key path the client's own schema lacks.
  kUnknownKey
};

/// What a write did: the keys the service rejected, each with the value it
/// holds (R39), and the change events it caused for other clients (R37).
struct WriteResult {
  std::vector<PathValue> rejected;
  std::vector<Notice> notices;
};

/// What an entry reaches the world through: ports that outlive it.
// NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
struct Ports {
  Files &files;
  Watches &watches;
  Log &log;
  const Layout &layout;
  Loader &loader;
};
// NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What an entry can do (R40, R41). `current` has the file as last read or
/// written; `read-failing` can't read it and serves the values it has;
/// `unreachable` can't walk to it and serves the values held.
enum class EntryState : std::uint8_t { kCurrent, kReadFailing, kUnreachable };

/// Why a load is made. It decides whether the file is read whatever its
/// stamp, how a scope root gone is worded, and what a failed read serves.
enum class LoadCause : std::uint8_t {
  /// An open that makes the entry, or sets its schema afresh (R38).
  kFirst,
  /// Any other open.
  kOpen,
  /// The reload after a hand edit (R30).
  kFileEvent,
  /// The retry of a failed read (R41, R40).
  kReadRetry,
  /// A write: the debounce, a close, `FlushAll` or a write retry.
  kWrite
};

class Entry {
 public:
  /// The wait before a file is written after its first change not yet
  /// written (R21), and the settle before a hand edit is read (R30).
  static constexpr double kWriteDelayMs = 1000;
  static constexpr double kSettleMs = 200;
  /// The longest a read is put off by events that keep coming (R30).
  static constexpr double kSettleCapMs = 800;
  /// The first and the longest wait of the retries (R40, R41).
  static constexpr double kRetryFirstMs = 1000;
  static constexpr double kRetryCapMs = 60000;

  Entry(Address address, SchemaTree tree)
      : address_(std::move(address)),
        tree_(std::move(tree)),
        values_(Defaults(tree_)) {}

  [[nodiscard]] const Address &Where() const { return address_; }
  [[nodiscard]] const SchemaTree &Schema() const { return tree_; }
  [[nodiscard]] const Values &Held() const { return values_; }
  [[nodiscard]] EntryState State() const { return state_; }
  /// Whether any change, a client's or the service's, isn't on disk.
  [[nodiscard]] bool Unwritten() const { return unwritten_; }
  /// Whether keys clients wrote aren't on disk: what keeps an entry that no
  /// client holds, as R40 says.
  [[nodiscard]] bool ClientKeysUnwritten() const { return !written_.empty(); }
  /// R40: client keys are unwritten, and the last write failed or a fault
  /// holds the writes back. Derived, never stored.
  [[nodiscard]] bool Failing() const {
    return ClientKeysUnwritten() &&
           (last_write_failed_ || state_ != EntryState::kCurrent);
  }
  /// The class of the last client write the entry holds unwritten.
  [[nodiscard]] CapClass LastWriteClass() const { return last_class_; }

  [[nodiscard]] bool HasSharers() const { return !sharers_.empty(); }
  [[nodiscard]] bool HasClients() const {
    return !sharers_.empty() || !conflicted_.empty();
  }
  [[nodiscard]] std::size_t ClientCount() const {
    return sharers_.size() + conflicted_.size();
  }

  /// R38: the schema is set afresh: the values are the new schema's defaults
  /// and nothing of the file is held.
  void SetSchemaAfresh(SchemaTree tree);

  /// Adds a client that opened with this entry's schema, or one in conflict
  /// with the schema it opened with.
  void AddSharer(ClientRef client);
  void AddConflicted(ClientRef client, SchemaTree tree);
  /// Removes a client of either kind.
  void Remove(ClientRef client);
  [[nodiscard]] bool IsConflicted(ClientRef client) const {
    return conflicted_.contains(client);
  }
  /// A client's own schema: the entry's, or the one a client in conflict
  /// opened with.
  [[nodiscard]] const SchemaTree &TreeOf(ClientRef client) const;

  /// The one step that gets the document, for every cause. It applies what it
  /// found: the written keys over it (R31), R25's added keys, the state the
  /// load's kind gives, and a change event for each client holding the entry
  /// when values changed. Returns whether the service built the document and so
  /// writes it at once.
  bool Load(Ports &ports, LoadCause cause, double now,
            std::vector<Notice> &notices);

  /// R37 to R39, R48: applies the valid keys of a client's write, which the
  /// caller's class `writer_class` made, and starts the debounce. A client in
  /// conflict is acknowledged and nothing is stored.
  [[nodiscard]] std::expected<WriteResult, WriteProblem> Write(
      ClientRef from, CapClass writer_class, const std::vector<PathValue> &keys,
      double now);

  /// Writes the document now when changes are unwritten (R21, R31, R40).
  void WriteNow(Ports &ports, double now, std::vector<Notice> &notices);

  /// The first half of `WriteNow`, for a batch (R52): the checks and the load
  /// a write needs, then the text to write, or none when nothing is to be
  /// written now. What the write came to goes to `FinishWrite`.
  [[nodiscard]] std::optional<std::string> PrepareWrite(
      Ports &ports, double now, std::vector<Notice> &notices);
  /// The second half: the new stamp of the file, or why it wasn't written.
  void FinishWrite(Ports &ports, double now,
                   const std::expected<Stamp, FileFailure> &written);

  /// R30: a watched path changed, so the file is read again once it settles.
  void FileEvent(double now);

  /// When the entry next has something to do, if it does (R53).
  [[nodiscard]] std::optional<double> Due() const;
  /// Does what is due at `now`.
  void Act(Ports &ports, double now, std::vector<Notice> &notices);

 private:
  void MarkUnwritten(double now);
  void Publish(const Values &before, std::vector<Notice> &notices) const;
  /// Schedules a retry and logs it, unless one is already waiting.
  void ScheduleRetry(Ports &ports, LoadCause cause, int error, double now);
  /// The defaults, for an entry that has no values yet.
  void StartFromDefaults();
  /// Records a failed walk or read, and schedules its retry.
  void NoteFailure(Ports &ports, EntryState failed, LoadCause cause, int error,
                   double now);
  /// Takes the state a load's outcome puts the entry in. False when the walk
  /// failed and is tried again.
  bool SettleLoad(Ports &ports, const LoadOutcome &loaded, LoadCause cause,
                  double now);
  /// `Act`'s retry of a failed read or write.
  void ActOnRetry(Ports &ports, double now, std::vector<Notice> &notices);
  /// `Act`'s reload after a file event.
  void ActOnReload(Ports &ports, double now, std::vector<Notice> &notices);
  /// Takes the document a load gave: R31's rebase, R25's added keys, and the
  /// change events.
  void AdoptDocument(Ports &ports, LoadOutcome &loaded, double now,
                     std::vector<Notice> &notices);

  Address address_;
  SchemaTree tree_;
  kdl::Document doc_;
  Values values_;
  std::optional<Stamp> stamp_;
  std::set<ClientRef> sharers_;
  /// The clients in conflict (R38), each with the schema it opened with.
  std::map<ClientRef, SchemaTree> conflicted_;
  /// The keys clients wrote that aren't on disk.
  WrittenKeys written_;
  bool unwritten_ = false;
  bool last_write_failed_ = false;
  CapClass last_class_ = CapClass::kOther;
  EntryState state_ = EntryState::kCurrent;
  /// `current`: the debounce, or the write retry after a failed write.
  double write_due_ = 0;
  /// `read-failing`: the read retry. `unreachable`: the retry.
  double retry_due_ = 0;
  /// `current`: the reload after a file event.
  std::optional<double> reload_due_;
  /// When the events of the reload due began.
  double reload_first_ = 0;
  Backoff write_backoff_{kRetryFirstMs, kRetryCapMs};
  Backoff read_backoff_{kRetryFirstMs, kRetryCapMs};
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_CORE_ENTRY_H_
