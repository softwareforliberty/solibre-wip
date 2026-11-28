// The helper's processes (R9 to R13): starting a program as an identity,
// signalling it through its pidfd, collecting the children that end and ending
// every process of the two identities. The one place the helper forks.
#ifndef SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_PROCESS_OPS_H_
#define SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_PROCESS_OPS_H_

#include <sys/types.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/processes.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"

namespace solibre::display {

/// The programs the helper starts (R9, R10; desktop R10, R12), by the names
/// they are started under: the display bundle's two by their names there, an
/// app by the name of its entry.
inline constexpr std::string_view kWorkerCommand = "display-worker";
inline constexpr std::string_view kTestClientCommand = "test-client";
inline constexpr std::string_view kAppCommand = "app";
inline constexpr std::string_view kDesktopCommand = "desktop";

/// An identity's ids, from config/identities.kdl.
struct Ids {
  uid_t uid = 0;
  gid_t gid = 0;
};

/// `pidfd_open`, as a seam: a test makes it fail. Gives a descriptor, or -1
/// with `errno` set.
using PidfdOpener = int (*)(pid_t pid);

/// The system's `pidfd_open`.
int OpenPidfd(pid_t pid);

/// Ends every process of one user, as a seam: a test of the sweep over a folder
/// makes it do nothing. Gives whether the child ended by itself in time.
using EveryoneEnder = bool (*)(uid_t uid);

/// What the child of `EndEveryProcessWith` does once it has its ids: a test
/// replaces it.
using SweepChild = void (*)();

/// `SIGKILL` to every process `uid` may signal (R13), from a child whose
/// effective uid is `uid` and whose real and saved uids are the sweeper's,
/// which calls `kill(-1)`: the processes whose real or saved uid is `uid` or
/// the sweeper's, a fork that races the signal fails, and no process of `uid`
/// can stop the child. Waits for the child for a second; a child that is
/// stopped, late or ended by a signal is killed and reaped, and gives false.
bool EndEveryProcessOf(uid_t uid);

/// How long the helper's sweep goes on (R13), by the clock.
inline constexpr std::chrono::milliseconds kSweepTime{5000};

/// `EndEveryProcessOf` with what the child does left to the caller.
bool EndEveryProcessWith(uid_t uid, SweepChild child_does);

/// A program: the file it runs, its identity and its name. An app's file is
/// the bundle's, opened at its start, so its `image` is empty.
struct ProgramEntry {
  kit::UniqueFd image;
  Ids ids;
  std::string_view name;
};

/// The programs, by `Program`.
using Programs = std::array<ProgramEntry, 4>;

class ProcessTable final : public ProcessOps {
 public:
  /// The programs' images are `O_PATH` descriptors, opened before the helper
  /// drops its privileges. `processes_folder` is the folder the sweep reads
  /// (`/virtual/processes`).
  ProcessTable(Programs programs, std::string_view processes_folder,
               PidfdOpener open_pidfd = OpenPidfd,
               EveryoneEnder end_everyone = EndEveryProcessOf,
               std::chrono::milliseconds sweep_time = kSweepTime);

  [[nodiscard]] bool IsConnectedSeqpacket(int fd) override;

  /// Opens an app's entry with one `openat2` of `<root>/<folder>/<entry>`,
  /// following no symlink (desktop R10).
  [[nodiscard]] std::expected<kit::UniqueFd, int> OpenEntry(
      protocol::processes::BundleRoot root, std::string_view folder,
      std::string_view entry) override;

  /// Forks and runs the program as its identity. The child waits at a gate
  /// for a byte before it does anything, which `Release` writes once the
  /// `ok` is sent (R12); `Abandon` closes the gate unwritten, and the child
  /// ends with 127. When `pidfd_open` fails the gate closes unwritten, the
  /// child ends with 127 and the errno is given, so no started process lacks
  /// a pidfd.
  [[nodiscard]] std::expected<std::int32_t, int> Start(
      Program program, const kit::UniqueFd &given, std::span<const int> fds,
      std::string_view argument) override;

  [[nodiscard]] std::vector<ReapedProcess> Reap() override;

  /// Sends `signal` to a child or a claimed process in the table through its
  /// pidfd, as that process's identity (R11, R14): only the effective uid is
  /// set to it, and set back. A pid that is not in the table gives `ESRCH`.
  [[nodiscard]] std::expected<void, int> Signal(std::int32_t pid,
                                                int signal) override;

  /// Takes the process `pid` as held (R10): `pidfd_open`, then its status
  /// read after the pidfd exists, which must show the identity's real uid,
  /// then the pidfd checked still alive, so the status is of the process the
  /// pidfd names. A pid this table holds already is not claimed.
  [[nodiscard]] bool Claim(std::int32_t pid, Program program) override;

  /// Writes the gate's byte of a process `Start` left waiting, or closes the
  /// gate unwritten (R12). Neither does anything for a pid with no gate.
  void Release(std::int32_t pid) override;
  void Abandon(std::int32_t pid) override;

  /// The claimed processes whose pidfd says they ended, which are dropped
  /// (R11).
  [[nodiscard]] std::vector<std::int32_t> Gone() override;

  /// The claimed processes' pidfds, for the loop to watch.
  [[nodiscard]] std::vector<int> PidFds() const;

  /// Kills every process whose real uid is one of the three identities (each
  /// round first by `EndEveryProcessOf`, a child that is not done counting as
  /// one process found), every 50 ms and reaping its own
  /// children, until none remains or 5 seconds have passed (R13). Gives true
  /// when some remain, or when the processes cannot be read.
  [[nodiscard]] bool EndDisplayProcesses() override;

 private:
  struct Child {
    kit::UniqueFd pidfd;
    uid_t uid = 0;
    kit::UniqueFd gate;  // The write end, while the process waits at its gate.
  };

  // Takes the child the fork made once it has a pidfd.
  [[nodiscard]] std::expected<std::int32_t, int> Adopt(pid_t pid,
                                                       kit::UniqueFd gate_write,
                                                       uid_t uid);
  // One round of SIGKILL over the identities' processes: how many it found
  // alive, or nothing when the folder cannot be read.
  [[nodiscard]] std::optional<std::size_t> KillRound() const;
  // The process `pid` as held, when its status shows a uid of `wanted` and
  // the process is alive (S9): `pidfd_open`, then the status read after it,
  // then the pidfd checked still alive, so that the status is of the process
  // the pidfd names.
  [[nodiscard]] std::optional<Child> Verify(
      pid_t pid, std::span<const uid_t> wanted) const;
  // Kills the process `name` in the folder when it is an identity's and alive;
  // gives whether it was.
  [[nodiscard]] bool EndIfOurs(const std::string &name) const;

  // The uids of the identities the sweep ends the processes of.
  [[nodiscard]] std::array<uid_t, 3> Identities() const;

  Programs programs_;
  std::string processes_folder_;
  PidfdOpener open_pidfd_;
  EveryoneEnder end_everyone_;
  std::chrono::milliseconds sweep_time_;
  std::map<pid_t, Child> children_;
  std::map<pid_t, Child> claimed_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_PROCESS_OPS_H_
