// The helper's processes, over the system: the port `Processes` and
// `SeatSession` use. It holds no process yet: `Start` and `Signal` give the
// errno a helper that starts nothing would, and there is nothing to end.
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_SYS_PROCESS_OPS_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_SYS_PROCESS_OPS_H_

#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

#include "core/processes.h"

namespace solibre::display {

class ProcessTable : public ProcessOps {
 public:
  /// No descriptor is accepted yet, as nothing can be started with one.
  [[nodiscard]] bool IsConnectedSeqpacket(int fd) override;

  /// Starts nothing yet: gives `ENOSYS`.
  [[nodiscard]] std::expected<std::int32_t, int> Start(
      Program program, std::span<const int> fds,
      std::string_view argument) override;

  /// Signals nothing yet: no process is this helper's, so `ESRCH`.
  [[nodiscard]] std::expected<void, int> Signal(std::int32_t pid,
                                                int signal) override;

  /// Nothing is ended yet, and nothing remains.
  [[nodiscard]] bool EndDisplayProcesses() override;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_SYS_PROCESS_OPS_H_
