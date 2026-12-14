// The tools of the tool strip and what a drag draws with (image-editor R23).
#ifndef SOLIBRE_IMAGE_EDITOR_CORE_TOOL_H_
#define SOLIBRE_IMAGE_EDITOR_CORE_TOOL_H_

#include "core/pixels.h"

namespace solibre::imageeditor {

enum class Tool {
  kPencil,
  kBrush,
  kEraser,
  kLine,
  kRectangle,
  kEllipse,
  kFill,
  kEyedropper,
};

/// The smallest and largest size of the size slider.
inline constexpr int kMinSize = 1;
inline constexpr int kMaxSize = 64;

/// What a drag draws with, as they were at its press (R32).
struct DrawSettings {
  int size = 8;
  bool filled = false;
  Rgb color;
};

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_CORE_TOOL_H_
