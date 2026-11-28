// The desktop's restarts (desktop R33): each end of its process is followed by
// a start 1 second later, until the fourth within 60 seconds of the first of
// three, which says it keeps failing once and starts nothing more. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DESKTOP_RESTARTS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DESKTOP_RESTARTS_H_

#include <cstdint>
#include <optional>

#include "crash_count.h"

namespace solibre::display {

class DesktopRestarts {
 public:
  using Millis = std::int64_t;

  /// How long after an end the desktop starts again.
  static constexpr Millis kDelay = 1000;

  /// What an end of the desktop's process asks of the caller.
  enum class End : std::uint8_t {
    /// Start it again at `Deadline()`.
    kRestart,
    /// It keeps failing: print the line, once; it starts no more.
    kKeepsFailing,
    /// It had given up already: nothing.
    kGivenUp
  };

  /// The desktop's process ended, or failed to start, at `now`.
  [[nodiscard]] End Ended(Millis now);

  /// Whether it keeps failing: no restart will come.
  [[nodiscard]] bool GivenUp() const { return given_up_; }

  /// When the pending restart is due, if one is.
  [[nodiscard]] std::optional<Millis> Deadline() const { return restart_; }

  /// Whether the restart is due at `now`; it stays due until `Restarted`.
  [[nodiscard]] bool Due(Millis now) const {
    return restart_ && now >= *restart_;
  }

  /// The pending restart was carried out.
  void Restarted() { restart_.reset(); }

 private:
  CrashCount ends_;
  std::optional<Millis> restart_;
  bool given_up_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DESKTOP_RESTARTS_H_
