// The helper's processes (R9 to R12): starting a program as an identity and
// collecting the children that end. The one place the helper forks. Signalling
// and ending the identities' processes are not here yet.
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_SYS_PROCESS_OPS_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_SYS_PROCESS_OPS_H_

#include <sys/types.h>

#include <cstdint>
#include <expected>
#include <map>
#include <span>
#include <string_view>
#include <vector>

#include "core/processes.h"
#include "shared/unique_fd.h"

namespace solibre::display {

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

class ProcessTable final : public ProcessOps {
 public:
  /// `worker_program` and `test_client_program` are `O_PATH` descriptors of
  /// the two programs, opened before the helper drops its privileges.
  ProcessTable(UniqueFd worker_program, UniqueFd test_client_program,
               Ids worker, Ids app, PidfdOpener open_pidfd = OpenPidfd);

  [[nodiscard]] bool IsConnectedSeqpacket(int fd) override;

  /// Forks and runs the program as its identity. The child waits for a byte
  /// before it does anything, which the parent writes once the child has a
  /// pidfd; when `pidfd_open` fails, the byte is never written, the child
  /// ends with 127 and the errno is given, so no started process lacks a
  /// pidfd.
  [[nodiscard]] std::expected<std::int32_t, int> Start(
      Program program, std::span<const int> fds,
      std::string_view argument) override;

  [[nodiscard]] std::vector<ReapedProcess> Reap() override;

  /// Signals nothing yet: no process is this helper's, so `ESRCH`.
  [[nodiscard]] std::expected<void, int> Signal(std::int32_t pid,
                                                int signal) override;

  /// Nothing is ended yet, and nothing remains.
  [[nodiscard]] bool EndDisplayProcesses() override;

 private:
  struct Child {
    UniqueFd pidfd;
    uid_t uid = 0;
  };

  UniqueFd worker_program_;
  UniqueFd test_client_program_;
  Ids worker_;
  Ids app_;
  PidfdOpener open_pidfd_;
  std::map<pid_t, Child> children_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_SYS_PROCESS_OPS_H_
