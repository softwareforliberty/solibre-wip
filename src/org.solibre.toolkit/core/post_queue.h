// The one queue another thread may add to (toolkit-demo R55): `Post` appends
// under a lock and wakes the loop; the loop's thread drains it in order.
#ifndef SOLIBRE_TOOLKIT_CORE_POST_QUEUE_H_
#define SOLIBRE_TOOLKIT_CORE_POST_QUEUE_H_

#include <functional>
#include <mutex>
#include <vector>

#include "ports.h"

namespace solibre::toolkit::detail {

class PostQueue {
 public:
  /// A queue that wakes the loop through `waker`, which outlives it.
  explicit PostQueue(Waker &waker) : waker_(&waker) {}

  /// Appends `function` and wakes the loop. From any thread.
  void Post(std::function<void()> function);

  /// Takes everything posted so far, in order. From the loop's thread.
  [[nodiscard]] std::vector<std::function<void()>> Drain();

 private:
  Waker *waker_;
  std::mutex mutex_;
  std::vector<std::function<void()>> posted_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_POST_QUEUE_H_
