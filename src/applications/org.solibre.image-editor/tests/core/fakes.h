// A pixel allocator that fails on demand (image-editor R47).
#ifndef SOLIBRE_IMAGE_EDITOR_TESTS_CORE_FAKES_H_
#define SOLIBRE_IMAGE_EDITOR_TESTS_CORE_FAKES_H_

#include <cstddef>

#include "core/pixels.h"

namespace solibre::imageeditor::testing {

/// Allocates like `MallocPixels` until `budget` more blocks, then none.
class LimitedPixels final : public PixelAllocator {
 public:
  explicit LimitedPixels(std::size_t budget = static_cast<std::size_t>(-1))
      : budget_(budget) {}
  [[nodiscard]] void *Allocate(std::size_t bytes) override {
    if (budget_ == 0) {
      return nullptr;
    }
    --budget_;
    ++live_;
    return real_.Allocate(bytes);
  }
  void Free(void *block) override {
    --live_;
    real_.Free(block);
  }
  void SetBudget(std::size_t budget) { budget_ = budget; }
  [[nodiscard]] std::size_t Live() const { return live_; }

 private:
  MallocPixels real_;
  std::size_t budget_;
  std::size_t live_ = 0;
};

}  // namespace solibre::imageeditor::testing

#endif  // SOLIBRE_IMAGE_EDITOR_TESTS_CORE_FAKES_H_
