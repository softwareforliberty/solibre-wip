// The settle pings of one app (steadier-speed-checks R19): the serials of the
// pings the worker sent the app for the core's settle requests, oldest first,
// and which of them the connection took. The app answers in order, so only
// the oldest taken one is answered. Its memory grows only with the core's
// settles. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SETTLE_PINGS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SETTLE_PINGS_H_

#include <cstdint>
#include <deque>

namespace solibre::display {

class SettlePings {
 public:
  /// A settle ping `serial` was sent, `taken` when the connection took it.
  void Add(std::uint32_t serial, bool taken);

  /// The connection took the settle ping `serial`, once it could.
  void Taken(std::uint32_t serial);

  /// The app answered ping `serial`: whether it is the oldest settle ping
  /// and was taken, in which case it is no longer held.
  [[nodiscard]] bool Answer(std::uint32_t serial);

  /// The app is gone: no ping is held.
  void Clear();

 private:
  struct Ping {
    std::uint32_t serial = 0;
    bool taken = false;
  };

  std::deque<Ping> pings_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SETTLE_PINGS_H_
