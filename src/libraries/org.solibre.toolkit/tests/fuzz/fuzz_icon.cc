// A libFuzzer harness over the icon decoder (desktop Q2, R37): any bytes of at
// most 40 KiB give a raster of one to 96 pixels a side with a pixel for each
// place in it, or the unreadable-icon error, never a crash or a hang.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <utility>

#include <solibre/toolkit/error.h>

#include "core/icons.h"

namespace {

// Ends the run when `holds` doesn't.
void Require(bool holds) {
  if (!holds) {
    std::abort();
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  namespace detail = solibre::toolkit::detail;
  if (size > detail::kMaxIconBytes) {
    return 0;
  }
  const auto icon =
      detail::DecodePam(std::span<const std::uint8_t>(data, size));
  if (!icon) {
    Require(icon.error() == solibre::toolkit::Error::kIconUnreadable);
    return 0;
  }
  const auto side = static_cast<std::size_t>(detail::kMaxIconSide);
  Require(icon->width >= 1 && std::cmp_less_equal(icon->width, side));
  Require(icon->height >= 1 && std::cmp_less_equal(icon->height, side));
  Require(icon->pixels.size() == static_cast<std::size_t>(icon->width) *
                                     static_cast<std::size_t>(icon->height));
  Require(detail::Premultiplied(icon->pixels).size() == icon->pixels.size());
  return 0;
}
