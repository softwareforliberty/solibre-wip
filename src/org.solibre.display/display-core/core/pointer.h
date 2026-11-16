// The pointer's position on the screen (R15). Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_POINTER_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_POINTER_H_

#include "drawing/geometry.h"

namespace solibre::display {

/// A position in device pixels, always on a pixel of the screen.
class Pointer {
 public:
  /// Starts at the screen's centre.
  Pointer(int width, int height);

  /// Moves by `dx` and `dy` pixels, stopping at the screen's edges.
  void MoveBy(double dx, double dy);

  /// Maps `x` and `y`, each from 0 up to but not including 1 (libinput's
  /// range), over the whole screen: pixel n of w is the share from n/w up to
  /// (n+1)/w, so 0 is the first pixel and the largest value the last. A value
  /// outside that range stops at an edge.
  void MoveToFraction(double x, double y);

  [[nodiscard]] PointF Position() const { return position_; }

 private:
  void Clamp();

  int width_;
  int height_;
  PointF position_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_POINTER_H_
