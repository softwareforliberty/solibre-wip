#include "memfd_sealer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <utility>

#include <solibre/toolkit/error.h>

#include "core/ports.h"
#include "scene/limits.h"
#include "shared/sealed.h"

namespace solibre::toolkit::detail {
namespace {

// Whether a side is one a surface may have.
bool IsSide(int side) {
  return side > 0 &&
         static_cast<std::uint32_t>(side) <= display::scene::kMaxSurfaceSide;
}

}  // namespace

std::expected<std::shared_ptr<const SealedPixels>, Error> MemfdSealer::Seal(
    std::span<const std::uint32_t> pixels, int width, int height) {
  if (!IsSide(width) || !IsSide(height) ||
      pixels.size() !=
          static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {
    return std::unexpected(Error::kOutOfRange);
  }
  auto memory = display::MakeSealed(pixels.size_bytes());
  if (!memory) {
    return std::unexpected(Error::kOutOfRange);
  }
  const std::span<const std::byte> bytes = std::as_bytes(pixels);
  std::ranges::copy(bytes, memory->mapping.Data());
  return std::make_shared<const SealedMemfd>(std::move(memory->fd));
}

}  // namespace solibre::toolkit::detail
