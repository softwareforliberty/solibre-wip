// The settle pings of one app (steadier-speed-checks R19): the serials of the
// pings the worker sent the app for the core's settle requests, oldest first,
// and which of them the connection took. The app answers in order, so only
// the oldest taken one is answered. Its memory grows only with the core's
// settles, but holds at most kMaxSettlePings entries: a settle past that is
// covered by the newest entry, whose answer then stands for each settle it
// covers. The entries clear when the app is gone. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SETTLE_PINGS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SETTLE_PINGS_H_

#include <cstddef>
#include <cstdint>
#include <deque>

namespace solibre::display {

/// The most settle pings held, sent or kept, so an app that never answers
/// costs a fixed memory. The outbox keeps no more in its queue (its own cap).
inline constexpr std::size_t kMaxSettlePings = 16;

class SettlePings {
 public:
  /// What an app's pong did to the held settle pings.
  enum class Answered {
    /// Not the oldest settle ping, or one the connection never took.
    kNone,
    /// The oldest, taken ping of a core that has since restarted: held no
    /// more, and the new core has no settle outstanding for it.
    kOrphan,
    /// The oldest, taken ping: held no more, and its core awaits `settled`.
    kSettle,
  };

  /// What the oldest entry's answer was, and how many settles it covered.
  struct Result {
    Answered kind = Answered::kNone;
    std::uint32_t covered = 0;
  };

  /// Whether kMaxSettlePings pings are held: the next settle is covered by
  /// the newest, with `Cover`, and gets no ping.
  [[nodiscard]] bool Full() const;

  /// A settle ping `serial` was sent, `taken` when the connection took it,
  /// covering one settle. Not when `Full`.
  void Add(std::uint32_t serial, bool taken);

  /// One more settle is covered by the newest ping held. None when empty.
  void Cover();

  /// The connection took the settle ping `serial`, once it could.
  void Taken(std::uint32_t serial);

  /// The core restarted: every ping held belongs to the old core.
  void Orphan();

  /// The app answered ping `serial`: what that did, as `Result` says.
  [[nodiscard]] Result Answer(std::uint32_t serial);

  /// The app is gone: no ping is held.
  void Clear();

 private:
  struct Ping {
    std::uint32_t serial = 0;
    bool taken = false;
    bool orphan = false;
    std::uint32_t covered = 1;
  };

  std::deque<Ping> pings_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SETTLE_PINGS_H_
