// Shaped text as the draw list carries it, and the port that makes it. Pure.
#ifndef SOLIBRE_DISPLAY_DRAWING_GLYPHS_H_
#define SOLIBRE_DISPLAY_DRAWING_GLYPHS_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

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

/// A font token of a theme, by its place among the tokens' sorted names, so the
/// core and a worker that read one theme name the same font by the same id.
using FontId = std::size_t;

/// Which way a run of text reads, which is how HarfBuzz orders its glyphs.
enum class Direction : std::uint8_t { kLeftToRight, kRightToLeft };

/// An ISO 15924 tag, four letters packed as HarfBuzz packs them (the first
/// letter in the high byte), such as `Latn`. Zero is no script: the shaper
/// guesses it from the text.
using Script = std::uint32_t;

/// A face of the theme: a font token's, or one of its fallbacks, which takes
/// the token's size and weight (toolkit-demo R19).
struct FaceRef {
  FontId token = 0;
  /// The place among the theme's `fallback` nodes; none for the token's own
  /// font.
  std::optional<std::size_t> fallback;

  friend bool operator==(const FaceRef &, const FaceRef &) = default;
};

/// One glyph of a shaped run: its mask (empty for a colour face's), where it
/// sits from the pen, how far the pen then moves, and the byte offset in the
/// run's text of the cluster it belongs to.
struct ShapedGlyph {
  std::shared_ptr<const GlyphMask> mask;
  double x_offset = 0;
  double y_offset = 0;
  double advance = 0;
  std::size_t cluster = 0;
};

/// A run of one face, script and direction, shaped together. The glyphs are in
/// the order they are drawn, left to right whatever the direction, so a
/// right-to-left run holds its clusters from the last to the first.
struct ShapedRun {
  std::vector<ShapedGlyph> glyphs;
  double advance = 0;
};

/// A font's line: the ascender above the baseline (positive) and the
/// descender below it (negative), in device pixels.
struct FontMetrics {
  double ascender = 0;
  double descender = 0;
};

/// Shapes text in the fonts of a theme, at the scene's scale.
class TextShaper {
 public:
  TextShaper() = default;
  TextShaper(const TextShaper &) = delete;
  TextShaper &operator=(const TextShaper &) = delete;
  TextShaper(TextShaper &&) = delete;
  TextShaper &operator=(TextShaper &&) = delete;
  virtual ~TextShaper() = default;

  /// The run for `text` in the font `font` names; an id of no font of the
  /// theme gives an empty run.
  [[nodiscard]] virtual GlyphRun Shape(FontId font, std::string_view text) = 0;

  /// How many `fallback` fonts the theme has.
  [[nodiscard]] virtual std::size_t FallbackCount() const = 0;

  /// Whether the face maps the code point to a glyph of its own.
  [[nodiscard]] virtual bool Covers(FaceRef face, char32_t code_point) = 0;

  /// The line metrics of a token's font; zero for an id of no token.
  [[nodiscard]] virtual FontMetrics Metrics(FontId font) = 0;

  /// `text` as one run of the face, script and direction, keeping its
  /// clusters. A face with colour glyphs gives its advances and no masks
  /// (R19). A face of no font of the theme gives an empty run.
  [[nodiscard]] virtual ShapedRun ShapeRun(FaceRef face, std::string_view text,
                                           Direction direction,
                                           Script script) = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DRAWING_GLYPHS_H_
