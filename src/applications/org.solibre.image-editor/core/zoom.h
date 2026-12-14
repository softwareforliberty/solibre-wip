// The four zooms (image-editor R20, R21) and the pointer pixel (Definitions).
// Pure.
#ifndef SOLIBRE_IMAGE_EDITOR_CORE_ZOOM_H_
#define SOLIBRE_IMAGE_EDITOR_CORE_ZOOM_H_

#include "core/pixels.h"

namespace solibre::imageeditor {

enum class Zoom { k100, k200, k400, k800 };

/// The units one pixel shows as: 1, 2, 4 or 8.
[[nodiscard]] int UnitsPerPixel(Zoom zoom);

/// The zoom as the bottom bar shows it, such as `200%`.
[[nodiscard]] const char *ZoomLabel(Zoom zoom);

/// The pixel under the place (`x`, `y`) in units from the canvas's top left:
/// the floor of each over the zoom's units per pixel. It may lie outside the
/// canvas.
[[nodiscard]] PixelPoint PointerPixel(int x, int y, Zoom zoom);

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_CORE_ZOOM_H_
