// The pointer's position on the screen (R15). Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_POINTER_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_POINTER_H_

#include "geometry.h"

namespace solibre::display {

/// A position in device pixels, always on a pixel of the screen.
class Pointer {
 public:
  /// Starts at the screen's centre.
  Pointer(int width, int height);

  /// Moves by `dx` and `dy` pixels, stopping at the screen's edges.
  void MoveBy(double dx, double dy);

  /// Maps `x` and `y`, each from 0 to 1, over the whole screen: 0 is the
  /// first pixel and 1 the last. A value outside that range stops at an edge.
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
