// The core's one event loop: epoll over descriptors, SIGTERM through a
// signalfd and a timerfd (R20, R29).
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_LOOP_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_LOOP_H_

#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>

#include "shared/unique_fd.h"

namespace solibre::display {

/// Blocks SIGTERM, so that one that arrives waits for the loop's signalfd,
/// and the core exits 0 (R20). `main` calls it before anything else.
/// The errno on a failure.
std::expected<void, int> BlockTermination();

class EventLoop {
 public:
  using Handler = std::function<void(std::uint32_t events)>;

  /// Blocks SIGTERM, which `main` has done already (`BlockTermination`), and
  /// makes the epoll, signal and timer descriptors. The errno on a failure.
  static std::expected<std::unique_ptr<EventLoop>, int> Create();

  /// Calls `handler` with the epoll events whenever `fd` is readable. The
  /// descriptor stays the caller's and must stay open while the loop runs.
  /// The errno when the epoll refuses it, such as `EEXIST` for one watched
  /// already, whose handler stays.
  std::expected<void, int> Watch(int fd, Handler handler);

  /// Stops watching `fd`, from any handler, its own included, and before it
  /// is closed. Nothing happens for one that isn't watched.
  void Unwatch(int fd);

  /// Calls the timer's handler once at `at_ms`, on the monotonic clock of
  /// `NowMs`, or at once for a time that has passed. Arming again moves it.
  void ArmTimer(double at_ms);
  void DisarmTimer();
  void OnTimer(std::function<void()> handler) {
    timer_handler_ = std::move(handler);
  }

  /// Ends `Run` with `status` once the handler that called it returns.
  void Stop(int status) {
    status_ = status;
    stopped_ = true;
  }

  /// Runs until a handler stops it, or SIGTERM arrives, which is status 0.
  int Run();

 private:
  EventLoop(UniqueFd epoll, UniqueFd signals, UniqueFd timer)
      : epoll_(std::move(epoll)),
        signals_(std::move(signals)),
        timer_(std::move(timer)) {}

  void OnSignal();
  void OnTimerReady();

  UniqueFd epoll_;
  UniqueFd signals_;
  UniqueFd timer_;
  std::map<int, std::shared_ptr<Handler>> handlers_;
  std::function<void()> timer_handler_;
  int status_ = 0;
  bool stopped_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_LOOP_H_
