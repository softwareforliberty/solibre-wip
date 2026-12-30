// The pixel leases the core's tests give windows: one that says when it is let
// go, and one that holds pixels to draw.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_CORE_PIXEL_LEASES_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_CORE_PIXEL_LEASES_H_

#include <cstdint>
#include <utility>
#include <vector>

#include "display-core/core/pixels.h"

namespace solibre::display::testing {

/// A lease that counts itself in `alive` while it exists.
class CountedLease final : public PixelLease {
 public:
  explicit CountedLease(int *alive) : alive_(alive) { ++*alive_; }
  ~CountedLease() override { --*alive_; }
  [[nodiscard]] PixelView View() const override { return {}; }

  CountedLease(const CountedLease &) = delete;
  CountedLease &operator=(const CountedLease &) = delete;
  CountedLease(CountedLease &&) = delete;
  CountedLease &operator=(CountedLease &&) = delete;

 private:
  int *alive_;
};

/// A lease over pixels of `width` by `height`, with no padding between rows.
class PixelBlock final : public PixelLease {
 public:
  PixelBlock(std::vector<std::uint32_t> pixels, int width, int height)
      : pixels_(std::move(pixels)), width_(width), height_(height) {}
  [[nodiscard]] PixelView View() const override {
    return {.pixels = pixels_,
            .width = width_,
            .height = height_,
            .stride = width_};
  }

 private:
  std::vector<std::uint32_t> pixels_;
  int width_;
  int height_;
};

}  // namespace solibre::display::testing

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_CORE_PIXEL_LEASES_H_
