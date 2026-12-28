#include "field_drawing.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <utility>

#include "scene/selection.h"
#include "scene/text_layout.h"

namespace solibre::display {
namespace {

// jscpd:ignore-start (the toolkit's editor snaps to the same boundaries)
// The last grapheme boundary of `layout` at or before `byte`, or 0.
std::size_t BoundaryAtOrBefore(const TextLayout &layout, std::size_t byte) {
  const auto after = std::upper_bound(
      layout.stops.begin(), layout.stops.end(), byte,
      [](std::size_t at, const CaretStop &stop) { return at < stop.byte; });
  return after == layout.stops.begin() ? 0 : std::prev(after)->byte;
}
// jscpd:ignore-end

}  // namespace

void FieldDrawing::Select(std::size_t caret, std::size_t anchor) {
  caret_ = caret;
  anchor_ = anchor;
}

void FieldDrawing::TextSet(std::size_t end) { Select(end, end); }

void FieldDrawing::Settle(const TextLayout &layout) {
  for (std::size_t *byte : {&caret_, &anchor_}) {
    *byte = BoundaryAtOrBefore(layout, *byte);
  }
}

std::optional<std::pair<std::size_t, std::size_t>> FieldDrawing::Selection()
    const {
  return SelectionBetween(caret_, anchor_);
}

double FieldDrawing::Scroll(const TextLayout &layout, double inner_width) {
  const double x = layout.CaretX(caret_);
  if (x < scroll_) {
    scroll_ = x;
  } else if (x > scroll_ + inner_width) {
    scroll_ = x - inner_width;
  }
  const double most = std::max(0.0, layout.width - inner_width);
  scroll_ = std::clamp(scroll_, 0.0, most);
  return scroll_;
}

}  // namespace solibre::display
