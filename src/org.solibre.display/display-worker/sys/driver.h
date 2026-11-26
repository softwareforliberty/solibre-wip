// The worker's driver: gives `Worker` what the loop reads, and the loop what
// `Worker` asks for. It decodes each packet, prints a protocol error as
// R21 and the Messages table say and ends the loop with its status, and
// takes the reconnect connection from the display alone (R21, R23, R33).
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_DRIVER_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_DRIVER_H_

#include <sys/types.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>

#include "core/worker.h"
#include "kit/unique_fd.h"
#include "sys/core_channel.h"
#include "sys/loop.h"
#include "sys/output.h"

namespace solibre::display {

class Driver final : public LoopHandler {
 public:
  /// Prints one line to the kernel log.
  using Print = std::function<void(std::string_view)>;

  Driver(Worker &worker, Output &output, CoreChannel &core, Print print)
      : worker_(&worker),
        output_(&output),
        core_(&core),
        print_(std::move(print)) {}

  /// Feeds the first channel's packets to the worker until its theme is in
  /// use (R21): true when it is, false after printing why not.
  [[nodiscard]] bool Start();

  /// The status the worker ends with: the one a protocol error or `Worker`
  /// asked for, or 1.
  [[nodiscard]] int ExitStatus() const;

  /// Connects the loop whose `Stop` ends the worker, and the reconnect
  /// listener that connections are taken from.
  void Attach(Loop &loop, int listener, uid_t display_uid);

  /// The milliseconds a wait to `deadline` takes from `now`, both in
  /// microseconds: rounded up, so the wait never ends before the deadline,
  /// 0 when the deadline has passed, and at most `INT_MAX`.
  [[nodiscard]] static int MillisecondsUntil(std::int64_t deadline,
                                             std::int64_t now);

  void OnCorePacket(Incoming &&packet) override;
  void OnAppPacket(Incoming &&packet) override;
  void OnAppEnded() override;
  bool WantsAppWritable() override;
  void OnAppWritable() override;
  void OnChannelLost() override;
  kit::UniqueFd TakeReconnect() override;
  void OnReconnected() override;
  int WaitMs() override;
  void OnTimeout() override;

 private:
  void Finish();
  void Core(Incoming &&packet);
  void Fail(std::string_view side, std::string_view problem, int status);

  Worker *worker_;
  Output *output_;
  CoreChannel *core_;
  Print print_;
  Loop *loop_ = nullptr;
  int listener_ = -1;
  uid_t display_uid_ = 0;
  std::optional<int> failed_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_DRIVER_H_
