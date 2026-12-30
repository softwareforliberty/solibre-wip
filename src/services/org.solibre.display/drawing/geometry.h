// Rectangles in logical and device units, and the set of rectangles a frame
// redraws. Pure.
#ifndef SOLIBRE_DISPLAY_DRAWING_GEOMETRY_H_
#define SOLIBRE_DISPLAY_DRAWING_GEOMETRY_H_

#include <cstddef>
#include <cstdint>
#include <vector>

namespace solibre::display {

// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values with a comparison.
struct PointF {
  double x = 0;
  double y = 0;

  bool operator==(const PointF &) const = default;
};

/// A rectangle of fractional units: [x, x + width) by [y, y + height).
struct RectF {
  double x = 0;
  double y = 0;
  double width = 0;
  double height = 0;

  bool operator==(const RectF &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A rectangle of whole pixels.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value with a few questions to ask of it.
struct PixelRect {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;

  [[nodiscard]] bool Empty() const { return width <= 0 || height <= 0; }
  [[nodiscard]] int Right() const { return x + width; }
  [[nodiscard]] int Bottom() const { return y + height; }
  /// Whether `other` lies inside this rectangle. An empty one always does.
  [[nodiscard]] bool Contains(const PixelRect &other) const;
  bool operator==(const PixelRect &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The overlap of two rectangles, or an empty rectangle.
[[nodiscard]] PixelRect Intersect(const PixelRect &a, const PixelRect &b);

/// The smallest rectangle that holds both. An empty one adds nothing.
[[nodiscard]] PixelRect Bounding(const PixelRect &a, const PixelRect &b);

/// The pixels from the edge `left` to `right` and from `top` to `bottom`. It
/// keeps its place at `left` and `top`, but has no width, or no height, where
/// the far edge is not past the near one.
[[nodiscard]] PixelRect FromEdges(int left, int top, int right, int bottom);

/// The smallest whole-pixel rectangle that holds `rect`.
[[nodiscard]] PixelRect RoundOut(const RectF &rect);

/// `rect`, a length in logical units, in device pixels.
[[nodiscard]] RectF ToDevice(const RectF &rect, double scale);

/// Points in a logical unit: `pointer` events carry points (scene-workers
/// R38).
inline constexpr int kPointsPerUnit = 256;

/// The scale rounded to the nearest 1/256, which both programs use for every
/// length they draw or size (scene-workers Definitions).
[[nodiscard]] double RoundScale(double scale);

/// `units` logical units in device pixels at `scale`: rounded to the nearest
/// pixel, halves up.
[[nodiscard]] int DevicePixels(int units, double scale);

/// A set of pixels kept as at most 16 rectangles, which may overlap. A frame
/// drawn once per rectangle gives the same pixels where they overlap.
class Region {
 public:
  static constexpr std::size_t kMaxRects = 16;

  Region() = default;
  explicit Region(const PixelRect &rect) { Add(rect); }

  /// Adds nothing for an empty rectangle or one inside a rectangle held,
  /// replaces the rectangles held inside it, and when that leaves more than
  /// 16, replaces them all with their bounding rectangle.
  void Add(const PixelRect &rect);
  void Add(const Region &other);

  /// The rectangles of this region that lie in `bounds`, cut to it.
  [[nodiscard]] Region Intersect(const PixelRect &bounds) const;
  /// Whether one rectangle held holds all of `rect`.
  [[nodiscard]] bool Covers(const PixelRect &rect) const;
  /// The pixels in the union of the rectangles, an overlap counted once.
  [[nodiscard]] std::int64_t Area() const;

  [[nodiscard]] bool Empty() const { return rects_.empty(); }
  [[nodiscard]] const std::vector<PixelRect> &Rects() const { return rects_; }

 private:
  std::vector<PixelRect> rects_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DRAWING_GEOMETRY_H_
