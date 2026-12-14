// A canvas pixel as the screen shows it (image-editor R20): over the
// checkerboard of 8-unit squares of `#ffffff` and `#d0d0d0`, as opaque
// `0x00RRGGBB`. Pure.
#ifndef SOLIBRE_IMAGE_EDITOR_CORE_CHECKER_H_
#define SOLIBRE_IMAGE_EDITOR_CORE_CHECKER_H_

#include <cstdint>
#include <vector>

#include "core/canvas.h"
#include "core/zoom.h"

namespace solibre::imageeditor {

/// The pixel (`x`, `y`) of `color` over its checkerboard square at `zoom`.
[[nodiscard]] std::uint32_t Composite(int x, int y, Rgba color, Zoom zoom);

/// The pixels of `rect`, which lies inside the canvas, composited, row by
/// row.
[[nodiscard]] std::vector<std::uint32_t> CompositeRect(const Canvas &canvas,
                                                       const PixelRect &rect,
                                                       Zoom zoom);

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_CORE_CHECKER_H_
