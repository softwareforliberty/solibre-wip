// The not-responding watch of one app (R48, R49): when a ping is due, which
// one is outstanding and since when, and when the app has not answered for 5
// seconds. It reads no clock and sets no timer: the worker gives it the time
// and asks for its deadline. Pure. It owns the worker's one ping serial
// sequence, which the settle pings share (steadier-speed-checks R19).
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_PING_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_PING_H_

#include <cstdint>
#include <expected>
#include <optional>
#include <string>

namespace solibre::display {

/// What a `pong` brought about.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain result that the worker reads.
struct PongResult {
  /// The app had been marked not responding, and is no longer.
  bool ends_not_responding = false;
  /// The due ping to send now, which is outstanding from now.
  std::optional<std::uint32_t> ping;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class PingWatch {
 public:
  /// How long a ping may go unanswered, in microseconds.
  static constexpr std::int64_t kTimeout = 5000000;

  /// The event that just ended, at `now` in microseconds, sent the app a
  /// message if `sent_to_app` (R48). The serial of the ping to send at once,
  /// which is outstanding from `now` whether the connection takes it or
  /// keeps it; none when no ping is due or one is outstanding, in which case
  /// the due one waits for its pong.
  [[nodiscard]] std::optional<std::uint32_t> AfterEvent(std::int64_t now,
                                                        bool sent_to_app);

  /// The next serial of the worker's one sequence, for a settle ping.
  [[nodiscard]] std::uint32_t TakeSerial();

  /// Whether the outstanding watch ping has serial `serial`.
  [[nodiscard]] bool Awaits(std::uint32_t serial) const;

  /// The connection took the ping `serial`, at once or once it could.
  void Taken(std::uint32_t serial);

  /// The app answered ping `serial` at `now`. The problem when no taken ping
  /// of that serial is outstanding, which is a protocol error of the app's.
  [[nodiscard]] std::expected<PongResult, std::string> Pong(
      std::uint32_t serial, std::int64_t now);

  /// The time is `now`: whether the app became not responding.
  [[nodiscard]] bool OnTime(std::int64_t now);

  /// The app is gone (scene-workers R31): no more pings, and no mark.
  void AppGone();

  /// When the outstanding ping's 5 seconds end, in microseconds, and none
  /// when no ping is outstanding or the app is marked already: the watch's
  /// only timer.
  [[nodiscard]] std::optional<std::int64_t> Deadline() const;

  /// Whether the app is marked not responding.
  [[nodiscard]] bool NotResponding() const { return not_responding_; }

 private:
  std::uint32_t next_ = 0;
  std::optional<std::uint32_t> outstanding_;
  std::int64_t since_ = 0;
  bool taken_ = false;
  bool due_ = false;
  bool not_responding_ = false;
  bool gone_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_PING_H_
