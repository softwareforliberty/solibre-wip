// The line of a slider's tick marks (slider-follow-ups R11 to R14): a cell for
// the room before the first mark and one for each mark, whose grow factors
// place the marks along the track as the knob's spaces place the knob, so that
// they move with it when the slider's length changes (R7, R10).
#include "slider_ticks.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include <solibre/toolkit/widget.h>

#include "core/looks.h"
#include "core/node_state.h"
#include "core/tick_layout.h"
#include "parts.h"

namespace solibre::toolkit::detail {

namespace {

constexpr std::int32_t kWhole = std::numeric_limits<std::uint16_t>::max();

std::int32_t Units(double units) { return static_cast<std::int32_t>(units); }

// A mark's place from the line's start, of `kWhole`, which for a column is
// measured from the maximum.
std::int32_t Place(Axis axis, const ShownMark &mark) {
  const auto from_minimum =
      static_cast<std::int32_t>(std::lround(mark.share * kWhole));
  return axis == Axis::kColumn ? kWhole - from_minimum : from_minimum;
}

// The part, once it is in `parent`. A part in no window is never refused.
std::unique_ptr<SliderPart> JoinedPart(const Widget &parent, Properties look) {
  auto part = std::make_unique<SliderPart>(std::move(look));
  [[maybe_unused]] const auto joined = Parts::Join(parent, *part);
  return part;
}

// The shapes of a mark's boxes in a line `across` units thick: one on the far
// side of the knob, and with both sides one on the near side too.
std::vector<TickMarkShape> ShapesOf(const TickLook &look,
                                    const TickAcross &across,
                                    const ShownMark &mark) {
  const double center = across.knob_center.value_or(across.thickness / 2);
  double length = across.length;
  if (mark.middle) {
    length = across.middle_length;
  } else if (mark.end) {
    length = across.end_length;
  }
  const TickMarkShape shape = {.from = Units(center + across.start),
                               .length = Units(length),
                               .thickness = Units(look.thickness),
                               .role = look.role};
  if (!look.both_sides) {
    return {shape};
  }
  TickMarkShape near = shape;
  near.from = Units(center - across.start - length);
  return {shape, near};
}

}  // namespace

TickLine::TickLine(Axis axis, const TickLook &look, double knob_size,
                   std::vector<ShownMark> shown)
    : look_(look), shown_(std::move(shown)) {
  const TickAcross across = Across(look, knob_size);
  const std::int32_t thickness = Units(across.thickness);
  line_ = std::make_unique<SliderPart>(
      SliderTickLineLook(axis, {.across = thickness,
                                .knob_size = Units(knob_size),
                                .mark = Units(look.thickness),
                                .centered = !across.knob_center}));
  if (shown_.empty()) {
    return;
  }
  // The marks from the line's start, which for a column is the maximum's end.
  std::vector<ShownMark> marks = shown_;
  if (axis == Axis::kColumn) {
    std::ranges::reverse(marks);
  }
  std::int32_t from = 0;
  for (std::size_t cell = 0; cell <= marks.size(); ++cell) {
    const std::int32_t to =
        cell < marks.size() ? Place(axis, marks.at(cell)) : kWhole;
    Properties box = SliderTickCellLook(axis, thickness);
    box.item.grow = static_cast<std::uint16_t>(to - from);
    cells_.push_back(JoinedPart(*line_, std::move(box)));
    from = to;
    if (cell == 0) {
      continue;
    }
    for (const auto &shape : ShapesOf(look, across, marks.at(cell - 1))) {
      marks_.push_back(
          JoinedPart(*cells_.back(), SliderTickMarkLook(axis, shape)));
    }
  }
}

bool TickLine::Shows(const TickLook &look,
                     const std::vector<ShownMark> &shown) const {
  return look == look_ && shown == shown_;
}

}  // namespace solibre::toolkit::detail
