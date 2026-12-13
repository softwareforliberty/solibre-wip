#include "post_queue.h"

#include <functional>
#include <mutex>
#include <utility>
#include <vector>

namespace solibre::toolkit::detail {

void PostQueue::Post(std::function<void()> function) {
  {
    const std::scoped_lock lock(mutex_);
    posted_.push_back(std::move(function));
  }
  // After the lock, so a woken loop never waits for it.
  waker_->Wake();
}

std::vector<std::function<void()>> PostQueue::Drain() {
  const std::scoped_lock lock(mutex_);
  return std::exchange(posted_, {});
}

}  // namespace solibre::toolkit::detail
