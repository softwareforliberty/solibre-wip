// The wake of the toolkit's wait, from any thread, through an `eventfd`
// (toolkit-demo R55). It holds no rule of the loop.
#ifndef SOLIBRE_TOOLKIT_SYS_EVENT_FD_WAKER_H_
#define SOLIBRE_TOOLKIT_SYS_EVENT_FD_WAKER_H_

#include "core/ports.h"
#include "kit/unique_fd.h"

namespace solibre::toolkit::detail {

class EventFdWaker final : public Waker {
 public:
  /// A waker over a new `eventfd`; when the kernel gives none, `Fd` is -1 and
  /// `Wake` does nothing.
  EventFdWaker();

  /// Makes the descriptor readable, however many wakes came before.
  void Wake() override;

  /// The descriptor a wait polls for being readable, or -1.
  [[nodiscard]] int Fd() const { return fd_.Get(); }

  /// Reads the count back to 0, so the descriptor stops being readable.
  void Drain();

 private:
  kit::UniqueFd fd_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_SYS_EVENT_FD_WAKER_H_
