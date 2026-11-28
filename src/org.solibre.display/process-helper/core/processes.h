// The process helper's process side (R9 to R12): the checks and the limits of
// what it starts, claims and signals, over a port that does the system work.
// Pure.
#ifndef SOLIBRE_DISPLAY_PROCESS_HELPER_CORE_PROCESSES_H_
#define SOLIBRE_DISPLAY_PROCESS_HELPER_CORE_PROCESSES_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "kit/unique_fd.h"
#include "protocol/processes.h"
#include "shared/interface.h"

namespace solibre::display {

/// The programs the helper starts (R9 to R12; desktop R10 to R12): an app is a
/// bundle's entry.
enum class Program { kWorker, kTestClient, kApp, kDesktop };

/// A process the helper started that has ended: how, and its exit status or
/// the signal that killed it.
struct ReapedProcess {
  std::int32_t pid = 0;
  protocol::processes::EndedHow how = protocol::processes::EndedHow::kExited;
  std::int32_t value = 0;
};

/// What the helper asks of the system about processes.
class ProcessOps : public Interface {
 public:
  /// Whether `fd` is a connected `AF_UNIX` `SOCK_SEQPACKET` socket.
  [[nodiscard]] virtual bool IsConnectedSeqpacket(int fd) = 0;

  /// Opens the entry of an app bundle for a start (desktop R10): `folder`
  /// and `entry` beneath `root`, no symlink followed. Gives the file, or the
  /// errno: `ELOOP`, `ENOENT`, or `EACCES` for one that isn't a regular file.
  [[nodiscard]] virtual std::expected<kit::UniqueFd, int> OpenEntry(
      protocol::processes::BundleRoot root, std::string_view folder,
      std::string_view entry) = 0;

  /// Starts `program` as its identity with `fds` as descriptors 3, 4, ...
  /// and, when it is not empty, `argument` as its one argument, and leaves it
  /// waiting at its gate (R12). It runs the program's own file, or `image`
  /// when that is valid (a bundle's entry). Gives the pid, or the errno; a
  /// failure leaves no process.
  [[nodiscard]] virtual std::expected<std::int32_t, int> Start(
      Program program, const kit::UniqueFd &image, std::span<const int> fds,
      std::string_view argument) = 0;

  /// Collects every child that has ended since the last call, and gives those
  /// the helper started. A child it did not start, or whose start failed, is
  /// collected and not given (R12).
  [[nodiscard]] virtual std::vector<ReapedProcess> Reap() = 0;

  /// Sends `signal` to a process the helper started or claimed.
  [[nodiscard]] virtual std::expected<void, int> Signal(std::int32_t pid,
                                                        int signal) = 0;

  /// Takes a process the helper didn't start as one it holds (R10): true when
  /// it is alive with the real uid of `program`'s identity, and now held.
  [[nodiscard]] virtual bool Claim(std::int32_t pid, Program program) = 0;

  /// Opens the gate of a process `Start` left waiting, or closes it unwritten
  /// so that the process ends without running its program (R12).
  virtual void Release(std::int32_t pid) = 0;
  virtual void Abandon(std::int32_t pid) = 0;

  /// The claimed processes that have ended, which are then dropped (R11).
  [[nodiscard]] virtual std::vector<std::int32_t> Gone() = 0;

  /// Ends every process of `display-worker`, `app` and `desktop`, those this
  /// helper
  /// started and any other, for up to 5 seconds (R13). Gives true when some
  /// remain.
  [[nodiscard]] virtual bool EndDisplayProcesses() = 0;
};

/// scene-workers R13's sweep, once: the lines to print, which are R13's when
/// processes remain.
[[nodiscard]] std::vector<std::string> Sweep(ProcessOps &ops);

/// What a `start-*` came to.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the session reads.
struct Started {
  protocol::processes::Reply reply;
  /// The pid left waiting at its gate, when the start succeeded (R12).
  std::optional<std::int32_t> waiting;
};

/// What a `claim` came to (R10).
struct Claimed {
  protocol::processes::Reply reply;
  /// The listed pids that were not claimed, which are reported `gone`.
  std::vector<std::int32_t> gone;
  /// The sweep's lines, when both lists were empty.
  std::vector<std::string> lines;
  /// A pid listed twice: a protocol error, which ends the connection.
  bool invalid = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// One connection's processes: what it started or claimed and has not yet
/// seen end.
class Processes {
 public:
  /// The most apps one connection holds, claimed ones included (R9, R10), and
  /// the workers: one for each, and the desktop's (desktop Limits).
  static constexpr std::size_t kMaxApps = 16;
  static constexpr std::size_t kMaxWorkers = 17;

  explicit Processes(ProcessOps &ops) : ops_(&ops) {}

  /// Each takes its request by value, so that its descriptors are closed on
  /// every path out.
  [[nodiscard]] Started Handle(protocol::processes::StartWorker request);
  [[nodiscard]] Started Handle(
      const protocol::processes::StartTestClient &request);
  [[nodiscard]] Started Handle(protocol::processes::StartBundle request);
  [[nodiscard]] Started Handle(protocol::processes::StartDesktop request);
  [[nodiscard]] protocol::processes::Reply Handle(
      const protocol::processes::Signal &request);

  /// The first request of a connection (R10): sweeps when both lists are
  /// empty, otherwise claims each listed pid that is alive.
  [[nodiscard]] Claimed Handle(const protocol::processes::Claim &request);

  /// The `ended` for a reaped or gone process, or nothing when this
  /// connection does not hold it (R12). The process is no longer held.
  [[nodiscard]] std::optional<protocol::processes::Ended> Ended(
      std::int32_t pid, protocol::processes::EndedHow how, std::int32_t value);

 private:
  ProcessOps *ops_;
  std::set<std::int32_t> workers_;
  std::set<std::int32_t> apps_;
  std::set<std::int32_t> desktop_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_PROCESS_HELPER_CORE_PROCESSES_H_
