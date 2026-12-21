// The client library's public header (pinned-folders R25): the one header an
// app includes. A `Pins` client keeps the pinned folders that the
// pinned-places service owns, and follows every change at once.
#ifndef SOLIBRE_PINNED_PLACES_PINNED_PLACES_H_
#define SOLIBRE_PINNED_PLACES_PINNED_PLACES_H_

#include <chrono>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/pin_types.h"  // IWYU pragma: export

namespace solibre::pinned_places {

/// How a `Pins` client is opened.
struct Options {
  /// The socket to connect to; empty for the service's own (R26), which a
  /// test replaces.
  std::string_view socket_path;
};

/// One client of the pinned-places service (R25). Used from one thread. It
/// starts no thread, installs no signal handler and blocks only in
/// `AwaitSynced` (R30).
class Pins {
 public:
  /// Opens a client without waiting and never fails (R26). `lead` begins the
  /// line it writes the first time the service is unreachable (R32).
  [[nodiscard]] static Pins Open(std::string_view lead,
                                 const Options &options = {});

  /// Takes over the connection and the list of `other`, which is left empty
  /// and unusable.
  Pins(Pins &&other) noexcept;
  /// Closes this connection as the destructor does, then takes over `other`.
  Pins &operator=(Pins &&other) noexcept;
  Pins(const Pins &) = delete;
  Pins &operator=(const Pins &) = delete;

  /// Closes the connection without waiting; requests the service hasn't read
  /// are lost (R35).
  ~Pins();

  /// The list last received on the current connection, or the last one held,
  /// empty if none, with each of this client's unanswered requests applied in
  /// order (R27). It does no I/O.
  [[nodiscard]] const std::vector<std::string> &Pinned() const;

  /// R28: applies to `Pinned()` at once and sends `pin` of `path`. Gives
  /// whether `Pinned()` changed, or the refusal R1 gives, in which case
  /// nothing is sent.
  [[nodiscard]] std::expected<bool, Refusal> Pin(std::string_view path);
  /// As `Pin`, for `unpin` of `path` (R2).
  [[nodiscard]] std::expected<bool, Refusal> Unpin(std::string_view path);
  /// As `Pin`, for `follow`: each pin at or below `from` moves to the same
  /// place below `to` (R3).
  [[nodiscard]] std::expected<bool, Refusal> Follow(std::string_view from,
                                                    std::string_view to);
  /// As `Pin`, for `drop`: each pin at or below `path` is removed (R4).
  [[nodiscard]] std::expected<bool, Refusal> Drop(std::string_view path);

  /// Adds a listener, called in the order added, inside `Dispatch` only, with
  /// the new list each time `Pinned()` changes other than by this client's own
  /// request (R29).
  void OnChange(std::function<void(const std::vector<std::string> &)> listener);

  /// The descriptor that is readable while `Dispatch` has work, for the whole
  /// life of the client; -1 when it could not be made (R30).
  [[nodiscard]] int EventFd() const;

  /// Does all the work that is due without blocking (R30).
  void Dispatch();

  /// Whether the client holds a list received on its current connection and
  /// every request it sent is answered (R31).
  [[nodiscard]] bool Synced() const;

  /// Dispatches until `Synced()` or `deadline`, blocking on the descriptor
  /// alone between dispatches; a signal doesn't end it early (R31).
  void AwaitSynced(std::chrono::steady_clock::time_point deadline);

 private:
  struct Impl;
  explicit Pins(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::pinned_places

#endif  // SOLIBRE_PINNED_PLACES_PINNED_PLACES_H_
