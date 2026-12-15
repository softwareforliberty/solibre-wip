// A rope allocator for tests that can fail: it gives memory from the heap,
// fails the allocation numbered `fail_at` (or every one from it on), and
// counts what it gave and has not yet been given back.
#ifndef SOLIBRE_DISPLAY_TESTS_DISPLAY_WORKER_CORE_TRACKING_ALLOCATOR_H_
#define SOLIBRE_DISPLAY_TESTS_DISPLAY_WORKER_CORE_TRACKING_ALLOCATOR_H_

#include <cstddef>
#include <limits>

#include "scene/text_rope.h"

namespace solibre::display::testing {

class TrackingAllocator final : public scene::RopeAllocator {
 public:
  [[nodiscard]] void *Allocate(std::size_t bytes) override {
    const std::size_t number = allocations_++;
    if (number == fail_at_ || (from_ && number > fail_at_)) {
      return nullptr;
    }
    ++live_;
    live_bytes_ += bytes;
    return scene::DefaultRopeAllocator().Allocate(bytes);
  }

  void Deallocate(void *memory, std::size_t bytes) override {
    --live_;
    live_bytes_ -= bytes;
    scene::DefaultRopeAllocator().Deallocate(memory, bytes);
  }

  /// Fails the allocation numbered `number`, counting from this call.
  void FailAt(std::size_t number) {
    allocations_ = 0;
    fail_at_ = number;
    from_ = false;
  }
  /// Fails every allocation from the one numbered `number` on.
  void FailFrom(std::size_t number) {
    allocations_ = 0;
    fail_at_ = number;
    from_ = true;
  }
  /// Fails nothing, and starts counting again.
  void FailNone() {
    allocations_ = 0;
    fail_at_ = std::numeric_limits<std::size_t>::max();
    from_ = false;
  }

  /// Allocations asked for since the last `Fail...` call, failed ones too.
  [[nodiscard]] std::size_t Allocations() const { return allocations_; }
  /// Blocks given and not given back.
  [[nodiscard]] std::size_t Live() const { return live_; }
  [[nodiscard]] std::size_t LiveBytes() const { return live_bytes_; }

 private:
  std::size_t allocations_ = 0;
  std::size_t fail_at_ = std::numeric_limits<std::size_t>::max();
  bool from_ = false;
  std::size_t live_ = 0;
  std::size_t live_bytes_ = 0;
};

}  // namespace solibre::display::testing

#endif  // SOLIBRE_DISPLAY_TESTS_DISPLAY_WORKER_CORE_TRACKING_ALLOCATOR_H_
