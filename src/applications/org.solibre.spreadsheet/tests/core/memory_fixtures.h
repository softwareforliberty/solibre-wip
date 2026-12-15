// Shared by Spreadsheet's core tests: a memory that fails on a chosen
// allocation.
#ifndef SOLIBRE_SPREADSHEET_TESTS_CORE_MEMORY_FIXTURES_H_
#define SOLIBRE_SPREADSHEET_TESTS_CORE_MEMORY_FIXTURES_H_

#include <cstddef>
#include <cstdlib>

#include "core/sheet_memory.h"

// Test fixtures: plain helpers over the heap, named as the standard ones are.
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,misc-non-private-member-variables-in-classes,readability-identifier-naming,modernize-use-nodiscard,bugprone-unchecked-optional-access,google-runtime-int)
namespace solibre::spreadsheet::testing {

/// The heap, failing the allocation numbered `fail_at` (from 0) and every
/// one after it, or none when it is negative. It counts the memory live, so
/// a test sees a leak.
class FailingMemory final : public SheetMemory {
 public:
  explicit FailingMemory(long fail_at = -1) : fail_at_(fail_at) {}
  void *Allocate(std::size_t bytes) override {
    if (bytes == 0 || (fail_at_ >= 0 && count_ >= fail_at_)) {
      ++count_;
      return nullptr;
    }
    ++count_;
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
  [[nodiscard]] long count() const { return count_; }
  /// The bytes allocated and not yet freed.
  [[nodiscard]] long live() const { return live_; }

 private:
  long fail_at_;
  long count_ = 0;
  long live_ = 0;
};

}  // namespace solibre::spreadsheet::testing
// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,misc-non-private-member-variables-in-classes,readability-identifier-naming,modernize-use-nodiscard,bugprone-unchecked-optional-access,google-runtime-int)

#endif  // SOLIBRE_SPREADSHEET_TESTS_CORE_MEMORY_FIXTURES_H_
