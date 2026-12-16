#include "active_stack.h"

#include <cstdint>

namespace solibre::toolkit::detail {

void ActiveStack::SetStack(std::uint32_t window, const void *stack) {
  windows_[window].stack = stack;
}

void ActiveStack::Focus(std::uint32_t window) {
  windows_[window].focused = ++clock_;
}

void ActiveStack::Remove(std::uint32_t window) { windows_.erase(window); }

const void *ActiveStack::Pick(const void *app_stack) const {
  const void *picked = app_stack;
  std::uint64_t latest = 0;
  for (const auto &[id, window] : windows_) {
    if (window.stack != nullptr && window.focused > latest) {
      latest = window.focused;
      picked = window.stack;
    }
  }
  return picked;
}

}  // namespace solibre::toolkit::detail
