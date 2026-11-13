#include "cpu_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include "core/colour.h"
#include "core/draw_list.h"
#include "core/geometry.h"
#include "core/glyphs.h"
#include "coverage.h"
#include "raster.h"
#include "rounded.h"

namespace solibre::display {
namespace {

// Far past any screen, so that a huge value can still be an `int`.
constexpr double kLimit = 1e9;

/// The overlap of the cell [cell, cell + 1) with [low, high), 0 to 1.
double CellCoverage(double low, double high, int cell) {
  const double start = std::max(low, static_cast<double>(cell));
  const double end = std::min(high, static_cast<double>(cell) + 1);
  return std::clamp(end - start, 0.0, 1.0);
}

int ToByte(double coverage) {
  return static_cast<int>(std::lround(coverage * raster::kFull));
}

/// The row of `target` from column `x` for `count` pixels.
std::span<std::uint32_t> RowAt(PixelTarget &target, int y, int x, int count) {
  const auto start =
      (static_cast<std::size_t>(y) * static_cast<std::size_t>(target.stride)) +
      static_cast<std::size_t>(x);
  return target.pixels.subspan(start, static_cast<std::size_t>(count));
}

/// Draws one row of a rectangle that spans [low, high) across the columns,
/// `row_coverage` of each pixel vertically: a partly covered
/// column at each end, and the whole columns between them as one run.
void DrawRectRow(PixelTarget &target, int y, double low, double high,
                 double row_coverage, const Colour &colour) {
  const int first = static_cast<int>(std::floor(low));
  const int last = static_cast<int>(std::ceil(high)) - 1;
  const auto edge = [&](int column) {
    const double covered = CellCoverage(low, high, column) * row_coverage;
    raster::BlendRun(RowAt(target, y, column, 1), colour, ToByte(covered));
  };
  edge(first);
  if (last > first) {
    const int inner_start = first + 1;
    if (last > inner_start) {
      raster::BlendRun(RowAt(target, y, inner_start, last - inner_start),
                       colour, ToByte(row_coverage));
    }
    edge(last);
  }
}

/// A rectangle's pixels inside `area`, which holds its bounds.
void DrawFillRect(PixelTarget &target, const FillRect &fill,
                  const PixelRect &area) {
  const double left = std::max(fill.rect.x, static_cast<double>(area.x));
  const double right = std::min(fill.rect.x + fill.rect.width,
                                static_cast<double>(area.Right()));
  const double top = std::max(fill.rect.y, static_cast<double>(area.y));
  const double bottom = std::min(fill.rect.y + fill.rect.height,
                                 static_cast<double>(area.Bottom()));
  if (right <= left || bottom <= top) {
    return;
  }
  for (int y = area.y; y < area.Bottom(); ++y) {
    const double row_coverage = CellCoverage(top, bottom, y);
    if (row_coverage > 0) {
      DrawRectRow(target, y, left, right, row_coverage, fill.colour);
    }
  }
}

/// A border of `width` inside the rectangle: the rectangle less the one
/// that many units in, whose corners have that much less radius.
void DrawStroke(PixelTarget &target, const StrokeRoundedRect &stroke,
                const PixelRect &area, std::vector<std::uint8_t> &scratch) {
  const RoundedRect outer(stroke.rect, stroke.radius);
  std::optional<RoundedRect> inner;
  const RectF &rect = stroke.rect;
  if (rect.width > 2 * stroke.width && rect.height > 2 * stroke.width) {
    inner.emplace(RectF{rect.x + stroke.width, rect.y + stroke.width,
                        rect.width - (2 * stroke.width),
                        rect.height - (2 * stroke.width)},
                  std::max(outer.Radius() - stroke.width, 0.0));
  }
  DrawRounded(target, area, outer, inner, stroke.colour, scratch);
}

/// A run's glyphs, each mask placed on the pixel nearest its pen, which is
/// inside the run's bounds.
void DrawGlyphRun(PixelTarget &target, const DrawGlyphs &glyphs,
                  const PixelRect &area) {
  if (glyphs.run == nullptr) {
    return;
  }
  const auto pixel = [](double position) {
    return static_cast<int>(std::clamp(std::round(position), -kLimit, kLimit));
  };
  for (const PlacedGlyph &glyph : glyphs.run->glyphs) {
    if (glyph.mask == nullptr) {
      continue;
    }
    const GlyphMask &mask = *glyph.mask;
    const auto size = static_cast<std::size_t>(std::max(mask.width, 0)) *
                      static_cast<std::size_t>(std::max(mask.height, 0));
    if (size == 0 || mask.coverage.size() != size) {
      continue;
    }
    DrawCoverage(target, area,
                 {mask.coverage, mask.width, mask.height,
                  pixel(glyphs.origin.x + glyph.x) + mask.bearing_x,
                  pixel(glyphs.origin.y + glyph.y) - mask.bearing_y},
                 glyphs.colour);
  }
}

}  // namespace

void CpuRenderer::Draw(const Command &command, const PixelRect &area,
                       PixelTarget &target) {
  ++counts_.commands;
  if (const auto *fill = std::get_if<FillRect>(&command)) {
    DrawFillRect(target, *fill, area);
  } else if (const auto *rounded = std::get_if<FillRoundedRect>(&command)) {
    if (rounded->radius <= 0) {
      DrawFillRect(target, {rounded->rect, rounded->colour, rounded->clip},
                   area);
    } else {
      DrawRounded(target, area, RoundedRect(rounded->rect, rounded->radius),
                  std::nullopt, rounded->colour, scratch_);
    }
  } else if (const auto *stroke = std::get_if<StrokeRoundedRect>(&command)) {
    DrawStroke(target, *stroke, area, scratch_);
  } else if (const auto *polygon = std::get_if<FillPolygon>(&command)) {
    DrawPolygon(polygon->points, 0, false, polygon->colour, area, target);
  } else if (const auto *outline = std::get_if<StrokePolygon>(&command)) {
    DrawPolygon(outline->points, outline->width, true, outline->colour, area,
                target);
  } else if (const auto *glyphs = std::get_if<DrawGlyphs>(&command)) {
    DrawGlyphRun(target, *glyphs, area);
  }
}

void CpuRenderer::DrawPolygon(std::span<const PointF> points, double width,
                              bool outline, const Colour &colour,
                              const PixelRect &area, PixelTarget &target) {
  if (points.empty()) {
    return;
  }
  // The mask is made from the points as measured from the whole pixel that
  // holds the first one, so a polygon moved by whole pixels has the same.
  const int origin_x = static_cast<int>(std::floor(points.front().x));
  const int origin_y = static_cast<int>(std::floor(points.front().y));
  relative_.clear();
  for (const PointF &point : points) {
    relative_.push_back({point.x - origin_x, point.y - origin_y});
  }
  CachedMask &cache = outline ? outline_mask_ : fill_mask_;
  const bool same = cache.built && cache.width == width &&
                    std::ranges::equal(cache.relative, relative_,
                                       [](const PointF &a, const PointF &b) {
                                         return a.x == b.x && a.y == b.y;
                                       });
  if (!same) {
    cache.relative = relative_;
    cache.width = width;
    cache.mask = outline ? StrokeMask(relative_, width) : FillMask(relative_);
    cache.built = true;
    ++counts_.masks_built;
  }
  const CoverageMask &mask = cache.mask;
  DrawCoverage(target, area,
               {mask.coverage, mask.width, mask.height, origin_x + mask.x,
                origin_y + mask.y},
               colour);
}

void CpuRenderer::Render(const DrawList &list, const Region &clip,
                         PixelTarget &target) {
  counts_ = {};
  bounds_.clear();
  for (const Command &command : list) {
    bounds_.push_back(BoundsOf(command));
  }
  const PixelRect screen{0, 0, target.width, target.height};
  for (const PixelRect &rect : clip.Rects()) {
    const PixelRect inside = Intersect(rect, screen);
    for (std::size_t i = 0; i < list.size(); ++i) {
      const PixelRect area = Intersect(bounds_.at(i), inside);
      if (!area.Empty()) {
        Draw(list.at(i), area, target);
      }
    }
  }
}

}  // namespace solibre::display
