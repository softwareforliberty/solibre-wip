// Shaped text as the draw list carries it, and the port that makes it. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_GLYPHS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_GLYPHS_H_

#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#include "roles.h"

namespace solibre::display {

/// One glyph's coverage bitmap, and where it sits from the pen.
struct GlyphMask {
  int width = 0;
  int height = 0;
  /// Pixels right of the pen to the bitmap's left edge.
  int bearing_x = 0;
  /// Pixels above the baseline to the bitmap's top edge.
  int bearing_y = 0;
  /// `width * height` bytes of coverage, row by row from the top.
  std::vector<std::uint8_t> coverage;
};

/// A glyph's mask and the pen's place for it, from the run's origin. The mask
/// is shared and immutable, so a run and any draw list holding it own it.
struct PlacedGlyph {
  std::shared_ptr<const GlyphMask> mask;
  double x = 0;
  double y = 0;
};

/// A line of text laid out left to right, from an origin on its baseline, in
/// device pixels.
struct GlyphRun {
  std::vector<PlacedGlyph> glyphs;
  /// The font's ascender, above the baseline (positive), and its descender,
  /// below it (negative): the same for any text in the font.
  double ascender = 0;
  double descender = 0;
  double advance = 0;
};

/// Shapes one line of text in the font of a role, at the scene's scale.
class TextShaper {
 public:
  TextShaper() = default;
  TextShaper(const TextShaper &) = delete;
  TextShaper &operator=(const TextShaper &) = delete;
  TextShaper(TextShaper &&) = delete;
  TextShaper &operator=(TextShaper &&) = delete;
  virtual ~TextShaper() = default;

  [[nodiscard]] virtual GlyphRun Shape(FontRole role,
                                       std::string_view text) = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_GLYPHS_H_
