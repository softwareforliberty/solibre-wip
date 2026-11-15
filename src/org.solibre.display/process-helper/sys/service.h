// The process helper's service: one `ProcessSession` per connection, over the
// generated `processes` codec (R9, R27). It also watches the helper's own
// `SIGCHLD` descriptor and the claimed processes' pidfds (R11).
#ifndef SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_SERVICE_H_
#define SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_SERVICE_H_

#include <expected>
#include <optional>
#include <string>
#include <vector>

#include "core/process_session.h"
#include "helper-common/sys/serve.h"
#include "kit/unique_fd.h"
#include "shared/transport.h"
#include "sys/process_ops.h"

namespace solibre::display {

/// Blocks `SIGCHLD` in the calling thread and gives a non-blocking,
/// close-on-exec descriptor that becomes readable when a child ends; or the
/// errno. The process helper's own, since `WatchStop` serves `SIGTERM` alone.
[[nodiscard]] std::expected<kit::UniqueFd, int> WatchChildren();

class ProcessService final : public Service {
 public:
  /// `children` is `WatchChildren`'s descriptor, which the service reads.
  ProcessService(ProcessTable &table, kit::UniqueFd children);

  Reaction Hello() override;
  Reaction Receive(Incoming &&incoming) override;
  void Delivered(bool sent) override;
  std::vector<int> Watched() override;
  Reaction OnWatched(int fd) override;
  Reaction Stopping() override;

  /// The connection is over, which sweeps once its claim arrived; or
  /// `SIGTERM` came with none open, which sweeps straight away (R13).
  std::vector<std::string> Ended() override;

 private:
  [[nodiscard]] Reaction OnChildren();

  ProcessTable *table_;
  kit::UniqueFd children_;
  std::optional<ProcessSession> session_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_SERVICE_H_
