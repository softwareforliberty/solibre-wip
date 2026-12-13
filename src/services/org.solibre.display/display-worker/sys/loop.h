// The worker's event loop: an `epoll` over the app connection, the core
// channel and the reconnect listener, with a timeout only to the
// deadline its handler names, so that a worker with nothing moving never wakes
// of itself (R21, R33, R46), and watching the app connection for writing
// only while the handler has something kept for it (R34, R48). It alone adds
// and removes watches.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_LOOP_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_LOOP_H_

#include <cstdint>
#include <expected>

#include "kit/unique_fd.h"
#include "shared/transport.h"
#include "sys/core_channel.h"

namespace solibre::display {

/// What the loop gives each event to. The worker's driver implements it; a
/// handler that stops the loop calls `Loop::Stop`.
class LoopHandler {
 public:
  LoopHandler() = default;
  LoopHandler(const LoopHandler &) = delete;
  LoopHandler &operator=(const LoopHandler &) = delete;
  LoopHandler(LoopHandler &&) = delete;
  LoopHandler &operator=(LoopHandler &&) = delete;
  virtual ~LoopHandler() = default;

  /// One packet of the core's current channel.
  virtual void OnCorePacket(Incoming &&packet) = 0;
  /// One packet of the app's connection.
  virtual void OnAppPacket(Incoming &&packet) = 0;
  /// The app's connection ended; it is no longer watched.
  virtual void OnAppEnded() = 0;
  /// The core's channel ended, after the loop stopped watching it and closed
  /// it, and after the handler that found it ended returned (R33).
  virtual void OnChannelLost() = 0;
  /// A connection waits on the reconnect listener: the one to use as the
  /// core's channel, or none when it isn't the display's (R33). The loop keeps
  /// it only while there is no channel, and closes it otherwise.
  virtual kit::UniqueFd TakeReconnect() = 0;
  /// The core's channel is the connection `TakeReconnect` gave.
  virtual void OnReconnected() = 0;
  /// Whether the handler has something kept for the app that its connection
  /// couldn't take (R34, R48), so the loop also waits for it to be writable.
  /// The loop asks before each wait.
  [[nodiscard]] virtual bool WantsAppWritable() = 0;
  /// The app's connection can take messages again.
  virtual void OnAppWritable() = 0;
  /// How many milliseconds the loop may wait for an event before it has work
  /// of its own (R46), or -1 for as long as it takes. The loop asks before
  /// each wait.
  [[nodiscard]] virtual int WaitMs() = 0;
  /// The wait ended with no event: the deadline has come.
  virtual void OnTimeout() = 0;
};

/// Makes the `epoll` descriptor, which can't be made once sandboxed.
[[nodiscard]] std::expected<kit::UniqueFd, int> MakeEpoll();

class Loop {
 public:
  /// The core channel's descriptor, now and after each reconnect, is watched
  /// as the loop finds it in `core`.
  Loop(kit::UniqueFd epoll, CoreChannel &core, LoopHandler &handler);

  /// Starts watching; the errno when the kernel refuses.
  [[nodiscard]] std::expected<void, int> WatchApp(int fd);
  [[nodiscard]] std::expected<void, int> WatchCore();
  [[nodiscard]] std::expected<void, int> WatchListener(int fd);

  /// Ends `Run` after the handler that called it returns.
  void Stop(int status);

  /// Waits for events and hands them out one packet at a time, until `Stop`;
  /// the status it was given, or 1 when waiting fails.
  [[nodiscard]] int Run();

 private:
  void Serve(int tag, std::uint32_t events);
  void ServeApp(std::uint32_t events);
  void WatchAppWriting();
  void ServeCore();
  void ServeListener();
  void CheckLost();
  void Unwatch(int fd);

  kit::UniqueFd epoll_;
  CoreChannel *core_;
  LoopHandler *handler_;
  int app_fd_ = -1;
  // Whether the app's descriptor is also watched for writing.
  bool app_writing_ = false;
  int listener_fd_ = -1;
  bool stopped_ = false;
  int status_ = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_LOOP_H_
