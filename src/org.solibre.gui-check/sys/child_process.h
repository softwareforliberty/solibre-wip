// The process gui-check runs as, and the children it starts as the non-root
// identity (R31).
#ifndef SOLIBRE_GUI_CHECK_SYS_CHILD_PROCESS_H_
#define SOLIBRE_GUI_CHECK_SYS_CHILD_PROCESS_H_

#include <sys/types.h>

#include <expected>
#include <functional>
#include <string>
#include <vector>

#include "sys/deadline.h"

namespace solibre::gui_check {

/// The real uid of this process.
[[nodiscard]] unsigned CurrentUid();

/// Why a read gave no line.
enum class ReadFailure { kTimedOut, kClosed };

/// A forked child that dropped to `display` (no groups, no privilege) and
/// runs a function with the write end of a pipe to its parent. Every wait is
/// bounded by a `Deadline`. The child is killed and reaped if it outlives the
/// object, or a wait for it.
class ChildProcess {
 public:
  /// Forks. The child closes every descriptor above stderr but the pipe's
  /// write end, drops to `display`, runs `body(report_fd)` and exits with its
  /// result; it exits 2 if it can't drop.
  [[nodiscard]] static std::expected<ChildProcess, std::string> Start(
      const std::function<int(int)> &body);

  ChildProcess(ChildProcess &&other) noexcept;
  ChildProcess &operator=(ChildProcess &&) = delete;
  ChildProcess(const ChildProcess &) = delete;
  ChildProcess &operator=(const ChildProcess &) = delete;
  ~ChildProcess();

  /// Reads one line the child wrote, without its newline.
  [[nodiscard]] std::expected<std::string, ReadFailure> ReadLine(
      Deadline deadline);

  /// Reads every line until the child closes the pipe.
  [[nodiscard]] std::expected<std::vector<std::string>, std::string> ReadLines(
      Deadline deadline);

  /// Waits for the child and gives its exit status. When the deadline passes
  /// first, kills the child, reaps it and gives the error.
  [[nodiscard]] std::expected<int, std::string> Wait(Deadline deadline);

 private:
  ChildProcess(pid_t pid, int read_fd) : pid_(pid), read_fd_(read_fd) {}

  /// Kills the child if it still runs, and reaps it.
  void Reap();

  pid_t pid_;
  int read_fd_;
  std::string pending_;
};

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_SYS_CHILD_PROCESS_H_
