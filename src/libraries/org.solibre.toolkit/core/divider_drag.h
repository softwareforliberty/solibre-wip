// A drag of a split view's divider: the width it gives the sidebar pane as the
// pointer moves (controls-state-in-app-part-1 R14). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_DIVIDER_DRAG_H_
#define SOLIBRE_TOOLKIT_CORE_DIVIDER_DRAG_H_

#include <algorithm>
#include <cmath>

namespace solibre::toolkit::detail {

/// One drag, from the press to its release.
class DividerDrag {
 public:
  /// A drag pressed at `place` across, in units, of a pane `width` units wide.
  /// `place` is measured against something the drag doesn't move.
  DividerDrag(double place, int width) : place_(place), width_(width) {}

  /// The pane's width with the pointer at `place`, between `least` and `most`.
  [[nodiscard]] int WidthAt(double place, int least, int most) const {
    // Held within the limits first, so a distance of any size rounds safely.
    return static_cast<int>(std::lround(std::clamp(width_ + (place - place_),
                                                   static_cast<double>(least),
                                                   static_cast<double>(most))));
  }

 private:
  double place_;
  int width_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_DIVIDER_DRAG_H_
