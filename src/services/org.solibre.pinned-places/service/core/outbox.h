// The packets a connection hasn't taken yet, in order (R16): a `changed`
// replaces a held one after the last held answer, and past a count or a size
// the connection is ended. Pure; no system call.
#ifndef SOLIBRE_PINNED_PLACES_SERVICE_CORE_OUTBOX_H_
#define SOLIBRE_PINNED_PLACES_SERVICE_CORE_OUTBOX_H_

#include <cstddef>
#include <deque>

#include "core/wire.h"

namespace solibre::pinned_places::service {

/// The packets waiting to be sent to one connection, in order, with the counts
/// past which the connection is ended (R16).
class Outbox {
 public:
  /// The most answers held (R16).
  static constexpr std::size_t kMostAnswers = 64;
  /// The most bytes held (R16).
  static constexpr std::size_t kMostBytes = std::size_t{64} * 1024;

  /// Holds `packet`, a `welcome` or an answer, after all held.
  void PushAnswer(Packet packet);

  /// Holds `packet`, a `changed`, after all held, replacing a held `changed`
  /// that follows the last held answer.
  void PushChanged(Packet packet);

  /// The first held packet, or none.
  [[nodiscard]] const Packet *Front() const;

  /// Drops the first held packet.
  void Pop();

  [[nodiscard]] bool Empty() const { return held_.empty(); }

  /// Whether more than `kMostAnswers` answers or `kMostBytes` bytes are held.
  [[nodiscard]] bool Overfull() const;

  /// Drops everything held.
  void Clear();

 private:
  struct Held {
    Packet packet;
    bool changed = false;
  };

  std::deque<Held> held_;
  std::size_t answers_ = 0;
  std::size_t bytes_ = 0;
};

}  // namespace solibre::pinned_places::service

#endif  // SOLIBRE_PINNED_PLACES_SERVICE_CORE_OUTBOX_H_
