// The helper's process side (R9 to R12): the checks and the limits of what it
// starts and signals, over a port that does the system work. Pure.
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_CORE_PROCESSES_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_CORE_PROCESSES_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <vector>

#include "protocol/seat.h"
#include "shared/interface.h"

namespace solibre::display {

/// The two programs the helper starts (R9, R10).
enum class Program { kWorker, kTestClient };

/// A process the helper started that has ended: how, and its exit status or
/// the signal that killed it.
struct ReapedProcess {
  std::int32_t pid = 0;
  protocol::seat::EndedHow how = protocol::seat::EndedHow::kExited;
  std::int32_t value = 0;
};

/// What the helper asks of the system about processes.
class ProcessOps : public Interface {
 public:
  /// Whether `fd` is a connected `AF_UNIX` `SOCK_SEQPACKET` socket.
  [[nodiscard]] virtual bool IsConnectedSeqpacket(int fd) = 0;

  /// Starts `program` as its identity with `fds` as descriptors 3, 4, ...
  /// and, when it is not empty, `argument` as its one argument. Gives the
  /// pid, or the errno; a failure leaves no process.
  [[nodiscard]] virtual std::expected<std::int32_t, int> Start(
      Program program, std::span<const int> fds, std::string_view argument) = 0;

  /// Collects every child that has ended since the last call, and gives those
  /// the helper started. A child it did not start, or whose start failed, is
  /// collected and not given (R12).
  [[nodiscard]] virtual std::vector<ReapedProcess> Reap() = 0;

  /// Sends `signal` to a process the helper started.
  [[nodiscard]] virtual std::expected<void, int> Signal(std::int32_t pid,
                                                        int signal) = 0;

  /// Ends every process of `display-worker` and `app`, those this helper
  /// started and any other, for up to 5 seconds (R13). Gives true when some
  /// remain.
  [[nodiscard]] virtual bool EndDisplayProcesses() = 0;
};

/// One connection's processes: what it started and has not yet seen end.
class Processes {
 public:
  /// The most workers, and the most apps, one connection holds (R9, R10).
  static constexpr std::size_t kMaxEach = 16;

  explicit Processes(ProcessOps &ops) : ops_(&ops) {}

  /// Each takes its request by value, so that its descriptors are closed on
  /// every path out.
  [[nodiscard]] protocol::seat::Reply Handle(
      protocol::seat::StartWorker request);
  [[nodiscard]] protocol::seat::Reply Handle(
      const protocol::seat::StartApp &request);
  [[nodiscard]] protocol::seat::Reply Handle(
      const protocol::seat::Signal &request);

  /// The `ended` for a reaped process, or nothing when this connection did not
  /// start it (R12). The process is no longer this connection's.
  [[nodiscard]] std::optional<protocol::seat::Ended> Ended(
      std::int32_t pid, protocol::seat::EndedHow how, std::int32_t value);

 private:
  ProcessOps *ops_;
  std::set<std::int32_t> workers_;
  std::set<std::int32_t> apps_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_CORE_PROCESSES_H_
