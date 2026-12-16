// A memory port over the heap that fails on a chosen allocation, shared by
// the tests of everything that allocates through the toolkit's port.
#ifndef SOLIBRE_TESTS_SUPPORT_CXX_FAILING_MEMORY_H_
#define SOLIBRE_TESTS_SUPPORT_CXX_FAILING_MEMORY_H_

#include <cstddef>
#include <cstdlib>
#include <optional>

#include <solibre/toolkit/memory.h>

// Test fixtures: plain helpers over the heap, named as the standard ones are.
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,misc-non-private-member-variables-in-classes,readability-identifier-naming,modernize-use-nodiscard,bugprone-unchecked-optional-access,google-runtime-int)
namespace solibre::testing {

/// The heap, failing the allocation numbered `fail_at` (from 0) and every
/// one after it, or none when it is negative. It counts the memory live, so
/// a test sees a leak.
class FailingMemory final : public toolkit::MemoryPort {
 public:
  explicit FailingMemory(long fail_at = -1) : fail_at_(fail_at) {}
  std::optional<void *> Allocate(std::size_t bytes) override {
    const bool fails = bytes == 0 || (fail_at_ >= 0 && count_ >= fail_at_);
    ++count_;
    if (fails) {
      return std::nullopt;
    }
    live_ += static_cast<long>(bytes);
    return std::malloc(bytes);
  }
  void Free(void *memory, std::size_t bytes) override {
    if (memory != nullptr) {
      live_ -= static_cast<long>(bytes);
    }
    std::free(memory);
  }
  /// Starts counting again from the allocation numbered 0, failing from
  /// `at` (none when it is negative).
  void FailFrom(long at) {
    fail_at_ = at;
    count_ = 0;
  }
  /// The allocations asked for since the count began.
  [[nodiscard]] long count() const { return count_; }
  /// The bytes allocated and not yet freed.
  [[nodiscard]] long live() const { return live_; }

 private:
  long fail_at_;
  long count_ = 0;
  long live_ = 0;
};

}  // namespace solibre::testing
// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,misc-non-private-member-variables-in-classes,readability-identifier-naming,modernize-use-nodiscard,bugprone-unchecked-optional-access,google-runtime-int)

#endif  // SOLIBRE_TESTS_SUPPORT_CXX_FAILING_MEMORY_H_
