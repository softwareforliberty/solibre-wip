#include "coverage.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "core/colour.h"
#include "core/draw_list.h"
#include "core/geometry.h"
#include "raster.h"

namespace solibre::display {
namespace {

constexpr double kHalf = 0.5;
// A mask of more pixels than this isn't made: no screen is as large.
constexpr std::int64_t kMaxMaskPixels = std::int64_t{1} << 24;
// Far past any screen, so that a huge value can still be an `int`.
constexpr double kLimit = 1e9;

int ToInt(double value) {
  return static_cast<int>(std::clamp(value, -kLimit, kLimit));
}

int ToByte(double coverage) {
  return static_cast<int>(
      std::lround(std::clamp(coverage, 0.0, 1.0) * raster::kFull));
}

// The whole-pixel rectangle that holds the points grown by `grow`, as an
// empty mask, or an empty rectangle when it is too large.
CoverageMask EmptyMaskFor(std::span<const PointF> points, double grow) {
  CoverageMask mask;
  if (points.empty()) {
    return mask;
  }
  PointF low = points.front();
  PointF high = points.front();
  for (const PointF &point : points) {
    low = {std::min(low.x, point.x), std::min(low.y, point.y)};
    high = {std::max(high.x, point.x), std::max(high.y, point.y)};
  }
  mask.x = ToInt(std::floor(low.x - grow));
  mask.y = ToInt(std::floor(low.y - grow));
  const std::int64_t width =
      std::int64_t{ToInt(std::ceil(high.x + grow))} - mask.x;
  const std::int64_t height =
      std::int64_t{ToInt(std::ceil(high.y + grow))} - mask.y;
  if (width <= 0 || height <= 0 || width * height > kMaxMaskPixels) {
    return mask;
  }
  mask.width = static_cast<int>(width);
  mask.height = static_cast<int>(height);
  return mask;
}

// The signed area that an edge covers to the right of each column of a row,
// added to `row` so that a running sum along the row is the coverage.
// `row` has a column more than the mask on each side.
class Accumulator {
 public:
  Accumulator(int width, int height)
      : stride_(static_cast<std::size_t>(width) + 2),
        height_(height),
        cells_(stride_ * static_cast<std::size_t>(height), 0.0) {}

  // The edge from `from` to `to`, in the mask's own coordinates.
  void AddEdge(PointF from, PointF to) {
    if (from.y == to.y) {
      return;
    }
    double direction = 1;
    if (from.y > to.y) {
      std::swap(from, to);
      direction = -1;
    }
    const double slope = (to.x - from.x) / (to.y - from.y);
    double x = from.x;
    const int first = std::max(ToInt(std::floor(from.y)), 0);
    const int last = std::min(ToInt(std::ceil(to.y)), height_);
    for (int y = first; y < last; ++y) {
      const double dy = std::min(static_cast<double>(y) + 1, to.y) -
                        std::max(static_cast<double>(y), from.y);
      const double next = x + (slope * dy);
      AddSpan(y, x, next, dy * direction);
      x = next;
    }
  }

  // The coverage of each pixel: the area summed along its row.
  [[nodiscard]] std::vector<std::uint8_t> Coverage(int width) const {
    std::vector<std::uint8_t> out;
    out.reserve(static_cast<std::size_t>(width) *
                static_cast<std::size_t>(height_));
    for (int y = 0; y < height_; ++y) {
      double sum = 0;
      for (int x = 0; x < width; ++x) {
        sum += cells_.at(Index(y, x));
        out.push_back(static_cast<std::uint8_t>(ToByte(std::abs(sum))));
      }
    }
    return out;
  }

 private:
  [[nodiscard]] std::size_t Index(int y, int x) const {
    return (static_cast<std::size_t>(y) * stride_) +
           static_cast<std::size_t>(x);
  }

  void Add(int y, int x, double amount) {
    const int column = std::clamp(x, 0, static_cast<int>(stride_) - 1);
    cells_.at(Index(y, column)) += amount;
  }

  // One row's part of an edge, going from column `from` to `to` over `area`
  // of height, split over the columns it crosses.
  void AddSpan(int y, double from, double to, double area) {
    const double low =
        std::clamp(std::min(from, to), 0.0, static_cast<double>(stride_ - 2));
    const double high =
        std::clamp(std::max(from, to), 0.0, static_cast<double>(stride_ - 2));
    const int low_cell = ToInt(std::floor(low));
    const int high_cell = ToInt(std::ceil(high));
    if (high_cell <= low_cell + 1) {
      const double middle =
          (kHalf * (low + high)) - static_cast<double>(low_cell);
      Add(y, low_cell, area - (area * middle));
      Add(y, low_cell + 1, area * middle);
      return;
    }
    const double inverse = 1 / (high - low);
    const double low_part = low - static_cast<double>(low_cell);
    const double first = kHalf * inverse * (1 - low_part) * (1 - low_part);
    const double high_part = high - static_cast<double>(high_cell) + 1;
    const double last = kHalf * inverse * high_part * high_part;
    Add(y, low_cell, area * first);
    if (high_cell == low_cell + 2) {
      Add(y, low_cell + 1, area * (1 - first - last));
    } else {
      const double second = inverse * (1.5 - low_part);
      Add(y, low_cell + 1, area * (second - first));
      for (int cell = low_cell + 2; cell < high_cell - 1; ++cell) {
        Add(y, cell, area * inverse);
      }
      const double before_last =
          second + (static_cast<double>(high_cell - low_cell - 3) * inverse);
      Add(y, high_cell - 1, area * (1 - before_last - last));
    }
    Add(y, high_cell, area * last);
  }

  std::size_t stride_;
  int height_;
  std::vector<double> cells_;
};

double DistanceToSegment(PointF point, PointF from, PointF to) {
  const double dx = to.x - from.x;
  const double dy = to.y - from.y;
  const double length = (dx * dx) + (dy * dy);
  double along = 0;
  if (length > 0) {
    along = std::clamp(
        (((point.x - from.x) * dx) + ((point.y - from.y) * dy)) / length, 0.0,
        1.0);
  }
  return std::hypot(point.x - (from.x + (along * dx)),
                    point.y - (from.y + (along * dy)));
}

std::span<std::uint32_t> RowAt(PixelTarget &target, int y, int x, int count) {
  const auto start =
      (static_cast<std::size_t>(y) * static_cast<std::size_t>(target.stride)) +
      static_cast<std::size_t>(x);
  return target.pixels.subspan(start, static_cast<std::size_t>(count));
}

}  // namespace

CoverageMask FillMask(std::span<const PointF> points) {
  CoverageMask mask =
      points.size() < 3 ? CoverageMask{} : EmptyMaskFor(points, 0);
  if (mask.width == 0) {
    return mask;
  }
  Accumulator accumulator(mask.width, mask.height);
  for (std::size_t i = 0; i < points.size(); ++i) {
    const PointF &from = points[i];
    const PointF &to = points[(i + 1) % points.size()];
    accumulator.AddEdge({from.x - mask.x, from.y - mask.y},
                        {to.x - mask.x, to.y - mask.y});
  }
  mask.coverage = accumulator.Coverage(mask.width);
  return mask;
}

CoverageMask StrokeMask(std::span<const PointF> points, double width) {
  const double half = width * kHalf;
  CoverageMask mask = (points.empty() || width <= 0)
                          ? CoverageMask{}
                          : EmptyMaskFor(points, half + 1);
  if (mask.width == 0) {
    return mask;
  }
  mask.coverage.reserve(static_cast<std::size_t>(mask.width) *
                        static_cast<std::size_t>(mask.height));
  for (int y = 0; y < mask.height; ++y) {
    for (int x = 0; x < mask.width; ++x) {
      const PointF centre{static_cast<double>(mask.x + x) + kHalf,
                          static_cast<double>(mask.y + y) + kHalf};
      double nearest = DistanceToSegment(centre, points.back(), points.front());
      for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        nearest = std::min(nearest,
                           DistanceToSegment(centre, points[i], points[i + 1]));
      }
      mask.coverage.push_back(
          static_cast<std::uint8_t>(ToByte(half + kHalf - nearest)));
    }
  }
  return mask;
}

void DrawCoverage(PixelTarget &target, const PixelRect &area,
                  const PlacedCoverage &mask, const Colour &colour) {
  const PixelRect inside =
      Intersect(area, PixelRect{mask.x, mask.y, mask.width, mask.height});
  for (int y = inside.y; y < inside.Bottom(); ++y) {
    const auto start = (static_cast<std::size_t>(y - mask.y) *
                        static_cast<std::size_t>(mask.width)) +
                       static_cast<std::size_t>(inside.x - mask.x);
    raster::BlendCoverage(
        RowAt(target, y, inside.x, inside.width), colour,
        mask.coverage.subspan(start, static_cast<std::size_t>(inside.width)));
  }
}

}  // namespace solibre::display
