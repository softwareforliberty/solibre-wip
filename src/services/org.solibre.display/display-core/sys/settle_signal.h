// The settle request (steadier-speed-checks R19): SIGUSR1, which the smoke
// flow sends from the guest shell, as a descriptor the loop watches.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_SETTLE_SIGNAL_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_SETTLE_SIGNAL_H_

#include <expected>
#include <utility>

#include "kit/unique_fd.h"

namespace solibre::display {

/// Blocks SIGUSR1 for the thread, so that a request waits on the descriptor
/// instead of ending the program; the errno when that fails.
[[nodiscard]] std::expected<void, int> BlockSettleRequests();

class SettleSignal {
 public:
  /// A signalfd for SIGUSR1, which must be blocked, or the errno when it
  /// cannot be made.
  [[nodiscard]] static std::expected<SettleSignal, int> Open();

  /// Takes every pending request off the queue: two that arrive before a read
  /// are one settle.
  void Drain() const;

  [[nodiscard]] int Fd() const { return fd_.Get(); }

 private:
  explicit SettleSignal(kit::UniqueFd fd) : fd_(std::move(fd)) {}

  kit::UniqueFd fd_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_SETTLE_SIGNAL_H_
