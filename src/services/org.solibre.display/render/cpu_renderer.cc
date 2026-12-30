#include "cpu_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include "coverage.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "pixels.h"
#include "raster.h"
#include "rounded.h"

namespace solibre::display {
namespace {

using pixels::CellCoverage;
using pixels::kLimit;
using pixels::RowAt;
using pixels::ToByte;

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
    raster::BlendRun(RowAt(target, y, inner_start, last - inner_start), colour,
                     ToByte(row_coverage));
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
  const RectF &rect = stroke.rect;
  // A rectangle no wider or higher than the border on both sides has no
  // inside: its inner rectangle is empty, and draws nothing.
  const double inset = 2 * stroke.width;
  const RoundedRect inner(RectF{.x = rect.x + stroke.width,
                                .y = rect.y + stroke.width,
                                .width = std::max(rect.width - inset, 0.0),
                                .height = std::max(rect.height - inset, 0.0)},
                          std::max(outer.Radius() - stroke.width, 0.0));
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
                 {.coverage = mask.coverage,
                  .width = mask.width,
                  .height = mask.height,
                  .x = pixel(glyphs.origin.x + glyph.x) + mask.bearing_x,
                  .y = pixel(glyphs.origin.y + glyph.y) - mask.bearing_y},
                 glyphs.colour);
  }
}

// Whether the view holds the pixels it says: a positive size, rows no
// shorter than they are wide, and every pixel of the last row.
bool IsWhole(const PixelView &view) {
  if (view.width <= 0 || view.height <= 0 || view.stride < view.width) {
    return false;
  }
  const auto rows = static_cast<std::size_t>(view.height - 1);
  return view.pixels.size() >= (rows * static_cast<std::size_t>(view.stride)) +
                                   static_cast<std::size_t>(view.width);
}

// `source` over `below` by `alpha` out of 255, each of red, green and blue
// rounded to the nearest.
std::uint32_t Blended(std::uint32_t source, std::uint32_t below, int alpha) {
  constexpr int kFull = 255;
  constexpr int kHalf = 127;
  constexpr std::uint32_t kByte = 0xFFU;
  std::uint32_t out = 0;
  for (const unsigned shift : {0U, 8U, 16U}) {
    const int from = static_cast<int>((source >> shift) & kByte);
    const int under = static_cast<int>((below >> shift) & kByte);
    const int mixed =
        ((from * alpha) + (under * (kFull - alpha)) + kHalf) / kFull;
    out |= static_cast<std::uint32_t>(mixed) << shift;
  }
  return out;
}

// A premultiplied `source` over `below`, source-over: each of red, green and
// blue is the source's (scaled by `opacity` out of 255) plus what is below
// it, less the source's alpha (scaled the same), rounded to the nearest and
// held to 255. The result is opaque, as the target has no alpha.
std::uint32_t PremultipliedOver(std::uint32_t source, std::uint32_t below,
                                int opacity) {
  constexpr int kFull = 255;
  constexpr int kHalf = 127;
  constexpr std::uint32_t kByte = 0xFFU;
  constexpr unsigned kAlphaShift = 24U;
  const auto scaled = [opacity](int value) {
    return opacity == kFull ? value : ((value * opacity) + kHalf) / kFull;
  };
  const int alpha = scaled(static_cast<int>((source >> kAlphaShift) & kByte));
  std::uint32_t out = 0;
  for (const unsigned shift : {0U, 8U, 16U}) {
    const int from = scaled(static_cast<int>((source >> shift) & kByte));
    const int under = static_cast<int>((below >> shift) & kByte);
    const int mixed =
        std::min(kFull, from + (((under * (kFull - alpha)) + kHalf) / kFull));
    out |= static_cast<std::uint32_t>(mixed) << shift;
  }
  return out;
}

/// The pixel of the source that the destination pixel at (`x`, `y`) takes.
std::uint32_t SourcePixel(const PixelView &view, const PixelRect &dest, int x,
                          int y) {
  const auto source_y =
      static_cast<std::int64_t>(y - dest.y) * view.height / dest.height;
  const auto source_x =
      static_cast<std::int64_t>(x - dest.x) * view.width / dest.width;
  return view.pixels[(static_cast<std::size_t>(source_y) *
                      static_cast<std::size_t>(view.stride)) +
                     static_cast<std::size_t>(source_x)];
}

/// A row of the source copied whole into the row of the target.
void CopyImageRow(std::span<std::uint32_t> out, const PixelView &view,
                  const PixelRect &dest, const PixelRect &area, int y) {
  const auto source_y = static_cast<std::size_t>(y - dest.y);
  std::ranges::copy(
      view.pixels.subspan((source_y * static_cast<std::size_t>(view.stride)) +
                              static_cast<std::size_t>(area.x - dest.x),
                          out.size()),
      out.begin());
}

/// A row of the target with each pixel of the image over it, scaled, at the
/// alpha.
void BlendImageRow(std::span<std::uint32_t> out, const DrawImage &image,
                   const PixelRect &area, int y, bool opaque) {
  const PixelView &view = image.source;
  for (std::size_t i = 0; i < out.size(); ++i) {
    const std::uint32_t source =
        SourcePixel(view, image.dest, area.x + static_cast<int>(i), y);
    if (view.premultiplied) {
      out[i] = PremultipliedOver(source, out[i], image.alpha);
    } else {
      out[i] = opaque ? source : Blended(source, out[i], image.alpha);
    }
  }
}

/// An image's pixels inside `area`, which holds its bounds: each pixel of the
/// box takes the source pixel at the floor of its place scaled to the source,
/// blended over what is there by `alpha` when that is under 255, and a box of
/// the source's size at full alpha takes whole rows.
void DrawImagePixels(PixelTarget &target, const DrawImage &image,
                     const PixelRect &area) {
  const PixelView &view = image.source;
  const PixelRect &dest = image.dest;
  if (dest.Empty() || !IsWhole(view) || image.alpha == 0) {
    return;
  }
  const bool opaque = image.alpha == kOpaque && !view.premultiplied;
  const bool same = view.width == dest.width && view.height == dest.height;
  for (int y = area.y; y < area.Bottom(); ++y) {
    const std::span<std::uint32_t> out = RowAt(target, y, area.x, area.width);
    if (opaque && same) {
      CopyImageRow(out, view, dest, area, y);
    } else {
      BlendImageRow(out, image, area, y, opaque);
    }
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
      DrawFillRect(target,
                   {.rect = rounded->rect,
                    .colour = rounded->colour,
                    .clip = rounded->clip},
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
  } else if (const auto *image = std::get_if<DrawImage>(&command)) {
    DrawImagePixels(target, *image, area);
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
    relative_.push_back({.x = point.x - origin_x, .y = point.y - origin_y});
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
               {.coverage = mask.coverage,
                .width = mask.width,
                .height = mask.height,
                .x = origin_x + mask.x,
                .y = origin_y + mask.y},
               colour);
}

void CpuRenderer::Render(const DrawList &list, const Region &clip,
                         PixelTarget &target) {
  counts_ = {};
  bounds_.clear();
  for (const Command &command : list) {
    bounds_.push_back(BoundsOf(command));
  }
  const PixelRect screen{
      .x = 0, .y = 0, .width = target.width, .height = target.height};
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
