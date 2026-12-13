// Seals an image's pixels in memory the worker may map (toolkit-demo R3): a
// memfd sealed through the shared sealed memory. It holds no rule of the loop.
#ifndef SOLIBRE_TOOLKIT_SYS_MEMFD_SEALER_H_
#define SOLIBRE_TOOLKIT_SYS_MEMFD_SEALER_H_

#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <utility>

#include <solibre/toolkit/error.h>

#include "core/ports.h"
#include "kit/unique_fd.h"

namespace solibre::toolkit::detail {

/// Pixels in a sealed memfd, which this object owns.
class SealedMemfd final : public SealedPixels {
 public:
  /// Holds `descriptor`.
  explicit SealedMemfd(kit::UniqueFd descriptor)
      : descriptor_(std::move(descriptor)) {}

  /// The memfd's descriptor.
  [[nodiscard]] int Descriptor() const override { return descriptor_.Get(); }

 private:
  kit::UniqueFd descriptor_;
};

class MemfdSealer final : public PixelSealer {
 public:
  /// Copies the pixels into a memfd sealed against shrinking, growing and
  /// further sealing. `Error::kOutOfRange` for a side of 0 or more than
  /// 2,048 pixels, for a count of pixels that is not the width times the
  /// height, and when the kernel gives no memory.
  [[nodiscard]] std::expected<std::shared_ptr<const SealedPixels>, Error> Seal(
      std::span<const std::uint32_t> pixels, int width, int height) override;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_SYS_MEMFD_SEALER_H_
