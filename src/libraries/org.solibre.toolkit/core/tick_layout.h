// Which of a slider's tick marks show (slider-follow-ups R8, R9). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_TICK_LAYOUT_H_
#define SOLIBRE_TOOLKIT_CORE_TICK_LAYOUT_H_

#include <vector>

#include "mark_values.h"

namespace solibre::toolkit::detail {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A mark that shows.
struct ShownMark {
  /// Where it is, as a share of the range from 0 at the minimum to 1.
  double share = 0;
  /// Whether it is the middle mark, or an end mark.
  bool middle = false;
  bool end = false;

  /// Whether both marks are the same.
  bool operator==(const ShownMark &other) const = default;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The marks of `values` that show on a track `track_length` units long, in
/// order from the minimum's end, with their centers no closer than `distance`
/// units, which is 0 for no closest distance.
[[nodiscard]] std::vector<ShownMark> ShownMarks(const MarkValues &values,
                                                double track_length,
                                                double distance);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TICK_LAYOUT_H_
