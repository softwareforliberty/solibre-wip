// The renderer interface (R26): a draw list of plain commands in device
// pixels, the pixels it draws into, and the port that draws it. Pure.
#ifndef SOLIBRE_DISPLAY_DRAWING_DRAW_LIST_H_
#define SOLIBRE_DISPLAY_DRAWING_DRAW_LIST_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include "colour.h"
#include "geometry.h"
#include "glyphs.h"

namespace solibre::display {

// Each command has the box it is clipped to, if any, and `Bounds()`: the
// whole-pixel rectangle it can touch, inside that clip. A renderer skips a
// command whose bounds miss the rectangle it draws. The commands are plain
// values with that one question to ask of them.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A rectangle filled with a colour.
struct FillRect {
  RectF rect;
  Colour colour;
  std::optional<PixelRect> clip;

  [[nodiscard]] PixelRect Bounds() const;
};

/// A rectangle with rounded corners, filled.
struct FillRoundedRect {
  RectF rect;
  double radius = 0;
  Colour colour;
  std::optional<PixelRect> clip;

  [[nodiscard]] PixelRect Bounds() const;
};

/// A border of `width` drawn inside a rounded rectangle.
struct StrokeRoundedRect {
  RectF rect;
  double radius = 0;
  double width = 1;
  Colour colour;
  std::optional<PixelRect> clip;

  [[nodiscard]] PixelRect Bounds() const;
};

/// A polygon, filled.
struct FillPolygon {
  std::vector<PointF> points;
  Colour colour;
  std::optional<PixelRect> clip;

  [[nodiscard]] PixelRect Bounds() const;
};

/// The outline of a polygon, `width` wide, centred on its edges. Its bounds
/// are the points' bounds grown by `width` on every side, which holds the
/// corners' joins.
struct StrokePolygon {
  std::vector<PointF> points;
  double width = 1;
  Colour colour;
  std::optional<PixelRect> clip;

  [[nodiscard]] PixelRect Bounds() const;
};

/// A shaped run, its origin on the baseline at the run's left end.
struct DrawGlyphs {
  std::shared_ptr<const GlyphRun> run;
  PointF origin;
  Colour colour;
  std::optional<PixelRect> clip;

  [[nodiscard]] PixelRect Bounds() const;
};

/// Read-only pixels of another owner, such as a window's buffer: XRGB8888, or
/// with `premultiplied` ARGB8888 whose red, green and blue are already scaled
/// by the alpha in the high byte.
struct PixelView {
  std::span<const std::uint32_t> pixels;
  int width = 0;
  int height = 0;
  /// The distance between rows, in pixels.
  int stride = 0;
  bool premultiplied = false;
};

/// A view's pixels copied into `dest`, scaled to it by nearest neighbour (a
/// row copy when the sizes match), or blended over what is there by `alpha`
/// when that is less than 255. A premultiplied view is always blended
/// source-over, by its own alpha and then `alpha`. The view must outlive the
/// draw list.
struct DrawImage {
  PixelView source;
  PixelRect dest;
  std::optional<PixelRect> clip;
  /// 255 copies; 0 draws nothing.
  std::uint8_t alpha = kOpaque;

  [[nodiscard]] PixelRect Bounds() const;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

using Command = std::variant<FillRect, FillRoundedRect, StrokeRoundedRect,
                             FillPolygon, StrokePolygon, DrawGlyphs, DrawImage>;
using DrawList = std::vector<Command>;

/// What `Command`'s alternative can touch.
[[nodiscard]] PixelRect BoundsOf(const Command &command);

/// XRGB8888 pixels the renderer draws into.
struct PixelTarget {
  std::span<std::uint32_t> pixels;
  int width = 0;
  int height = 0;
  /// The distance between rows, in pixels.
  int stride = 0;
};

/// Draws a list into a target.
class Renderer {
 public:
  Renderer() = default;
  Renderer(const Renderer &) = delete;
  Renderer &operator=(const Renderer &) = delete;
  Renderer(Renderer &&) = delete;
  Renderer &operator=(Renderer &&) = delete;
  virtual ~Renderer() = default;

  /// Draws `list` into `target`, writing no pixel outside `clip`.
  virtual void Render(const DrawList &list, const Region &clip,
                      PixelTarget &target) = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DRAWING_DRAW_LIST_H_
