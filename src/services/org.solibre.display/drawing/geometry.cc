#include "geometry.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace solibre::display {
namespace {

// The total length of the union of [first, second) intervals.
std::int64_t UnionLength(std::vector<std::pair<int, int>> spans) {
  std::ranges::sort(spans);
  std::int64_t length = 0;
  int reached = spans.front().first;
  for (const auto &[begin, end] : spans) {
    const int from = std::max(begin, reached);
    if (end > from) {
      length += end - from;
      reached = end;
    }
  }
  return length;
}

constexpr double kScaleSteps = 256;
constexpr double kHalf = 0.5;

}  // namespace

double RoundScale(double scale) {
  return std::round(scale * kScaleSteps) / kScaleSteps;
}

int DevicePixels(int units, double scale) {
  return static_cast<int>(std::floor((units * scale) + kHalf));
}

bool PixelRect::Contains(const PixelRect &other) const {
  return other.Empty() ||
         (other.x >= x && other.y >= y && other.Right() <= Right() &&
          other.Bottom() <= Bottom());
}

PixelRect Intersect(const PixelRect &a, const PixelRect &b) {
  const int left = std::max(a.x, b.x);
  const int top = std::max(a.y, b.y);
  const int right = std::min(a.Right(), b.Right());
  const int bottom = std::min(a.Bottom(), b.Bottom());
  if (right <= left || bottom <= top) {
    return {};
  }
  return {.x = left, .y = top, .width = right - left, .height = bottom - top};
}

PixelRect Bounding(const PixelRect &a, const PixelRect &b) {
  if (a.Empty()) {
    return b;
  }
  if (b.Empty()) {
    return a;
  }
  const int left = std::min(a.x, b.x);
  const int top = std::min(a.y, b.y);
  return {.x = left,
          .y = top,
          .width = std::max(a.Right(), b.Right()) - left,
          .height = std::max(a.Bottom(), b.Bottom()) - top};
}

PixelRect FromEdges(int left, int top, int right, int bottom) {
  return {.x = left,
          .y = top,
          .width = std::max(0, right - left),
          .height = std::max(0, bottom - top)};
}

PixelRect RoundOut(const RectF &rect) {
  const int left = static_cast<int>(std::floor(rect.x));
  const int top = static_cast<int>(std::floor(rect.y));
  const int right = static_cast<int>(std::ceil(rect.x + rect.width));
  const int bottom = static_cast<int>(std::ceil(rect.y + rect.height));
  return {.x = left, .y = top, .width = right - left, .height = bottom - top};
}

RectF ToDevice(const RectF &rect, double scale) {
  return {.x = rect.x * scale,
          .y = rect.y * scale,
          .width = rect.width * scale,
          .height = rect.height * scale};
}

void Region::Add(const PixelRect &rect) {
  if (rect.Empty() || std::ranges::any_of(rects_, [&](const PixelRect &held) {
        return held.Contains(rect);
      })) {
    return;
  }
  std::erase_if(rects_,
                [&](const PixelRect &held) { return rect.Contains(held); });
  rects_.push_back(rect);
  if (rects_.size() > kMaxRects) {
    PixelRect all;
    for (const PixelRect &held : rects_) {
      all = Bounding(all, held);
    }
    rects_ = {all};
  }
}

void Region::Add(const Region &other) {
  for (const PixelRect &rect : other.rects_) {
    Add(rect);
  }
}

Region Region::Intersect(const PixelRect &bounds) const {
  Region result;
  for (const PixelRect &rect : rects_) {
    result.Add(solibre::display::Intersect(rect, bounds));
  }
  return result;
}

bool Region::Covers(const PixelRect &rect) const {
  return std::ranges::any_of(
      rects_, [&](const PixelRect &held) { return held.Contains(rect); });
}

std::int64_t Region::Area() const {
  std::vector<int> edges;
  for (const PixelRect &rect : rects_) {
    edges.push_back(rect.x);
    edges.push_back(rect.Right());
  }
  std::ranges::sort(edges);
  const auto [first, last] = std::ranges::unique(edges);
  edges.erase(first, last);
  // Slice the union into columns between edges, and add up each column's
  // covered height.
  std::int64_t area = 0;
  for (std::size_t i = 0; i + 1 < edges.size(); ++i) {
    std::vector<std::pair<int, int>> spans;
    for (const PixelRect &rect : rects_) {
      if (rect.x <= edges[i] && rect.Right() >= edges[i + 1]) {
        spans.emplace_back(rect.y, rect.Bottom());
      }
    }
    if (!spans.empty()) {
      area += UnionLength(std::move(spans)) * (edges[i + 1] - edges[i]);
    }
  }
  return area;
}

}  // namespace solibre::display
