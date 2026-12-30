#include "area_drawing.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "drawing/geometry.h"
#include "scene/area_lines.h"
#include "scene/selection.h"

namespace solibre::display {
namespace {

// R6: held above or below the shown lines, a scroll of a line this often, in
// microseconds.
constexpr std::int64_t kAutoScrollInterval = 50'000;

}  // namespace

void AreaDrawing::Select(std::size_t caret, std::size_t anchor) {
  anchor_ = anchor;
  caret_ = caret;
}

std::optional<std::pair<std::size_t, std::size_t>> AreaDrawing::Selection()
    const {
  return SelectionBetween(caret_, anchor_);
}

void AreaDrawing::Hold(const PointF &at) {
  holding_ = true;
  drag_ = at;
  next_scroll_.reset();
}

void AreaDrawing::Track(const PointF &at, double view_top, double view_height,
                        std::int64_t now) {
  if (!holding_) {
    return;
  }
  drag_ = at;
  const bool outside = at.y < view_top || at.y >= view_top + view_height;
  if (!outside) {
    next_scroll_.reset();
  } else if (!next_scroll_) {
    next_scroll_ = now + kAutoScrollInterval;
  }
}

void AreaDrawing::Release() {
  holding_ = false;
  next_scroll_.reset();
}

std::optional<double> AreaDrawing::AutoScroll(std::int64_t now, double view_top,
                                              double view_height,
                                              AreaLines &lines) {
  if (!holding_ || !next_scroll_ || now < *next_scroll_) {
    return std::nullopt;
  }
  next_scroll_ = now + kAutoScrollInterval;
  const bool above = drag_.y < view_top;
  const double line = lines.PlaceOf(caret_).height;
  const double delta = above ? -line : line;
  // The line the scroll makes the first or the last shown.
  const double y =
      above ? view_top + delta + 1 : view_top + view_height + delta - 1;
  scrolled_to_ = {.x = drag_.x, .y = std::max(y, 0.0)};
  caret_ = lines.BoundaryAt(scrolled_to_);
  return delta;
}

std::optional<double> AreaDrawing::Reveal(double offset, double view_height,
                                          AreaLines &lines) const {
  const LinePlace place = lines.PlaceOf(caret_);
  if (place.top < offset) {
    return place.top;
  }
  if (place.top + place.height > offset + view_height) {
    return place.top + place.height - view_height;
  }
  return std::nullopt;
}

}  // namespace solibre::display
