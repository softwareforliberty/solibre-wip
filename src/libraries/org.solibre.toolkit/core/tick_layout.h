// Which of a slider's tick marks show, and where they are across it
// (slider-follow-ups R8, R9, R12). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_TICK_LAYOUT_H_
#define SOLIBRE_TOOLKIT_CORE_TICK_LAYOUT_H_

#include <cstdint>
#include <optional>
#include <string_view>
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

/// How thick a slider with no marks is, in units, which is also what a bar not
/// centered keeps of it to the knob's center (R12).
inline constexpr std::int32_t kPlainSliderThickness = 24;

/// A slider's marks' choices as numbers (R27), each at its default (R28).
struct TickLook {
  /// The defaults of the numbers below, and of the role.
  static constexpr double kDefaultDistance = 6;
  static constexpr double kRegularLength = 6;
  static constexpr double kRegularGap = 4;
  static constexpr double kPlainThickness = 1;
  static constexpr std::string_view kStrongRole = "slider.tick";

  /// Whether each mark is on both sides, not one.
  bool both_sides = false;
  /// Whether the middle mark, and the end marks, are longer.
  bool longer_middle = true;
  bool longer_ends = true;
  /// The closest the centers of neighboring marks may be; 0 is no closest.
  double distance = kDefaultDistance;
  /// Whether the bar is in the middle of the slider's box with one side too.
  bool centered = true;
  /// A plain mark's length, its gap from the knob, and its thickness.
  double length = kRegularLength;
  double gap = kRegularGap;
  double thickness = kPlainThickness;
  /// The theme role the marks draw in.
  std::string_view role = kStrongRole;

  /// Whether both looks are the same.
  bool operator==(const TickLook &other) const = default;
};

/// Where a slider's marks are, across its direction (R11, R12).
struct TickAcross {
  /// The slider's `auto` thickness.
  double thickness = 0;
  /// The knob's center from the top or left edge; none when in the middle.
  std::optional<double> knob_center;
  /// Where every mark starts, as a distance from the knob's center.
  double start = 0;
  /// How long the middle mark, an end mark and any other is.
  double middle_length = 0;
  double end_length = 0;
  double length = 0;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Where the marks of `look` are for a knob `knob_size` across.
[[nodiscard]] TickAcross Across(const TickLook &look, double knob_size);

/// The marks of `values` that show on a track `track_length` units long, in
/// order from the minimum's end, with their centers no closer than `distance`
/// units, which is 0 for no closest distance.
[[nodiscard]] std::vector<ShownMark> ShownMarks(const MarkValues &values,
                                                double track_length,
                                                double distance);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TICK_LAYOUT_H_
