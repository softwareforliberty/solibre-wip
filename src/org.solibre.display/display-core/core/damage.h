// What each buffer, and the kernel, must be told changed. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DAMAGE_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DAMAGE_H_

#include <cstddef>
#include <vector>

#include "geometry.h"

namespace solibre::display {

/// Keeps one region of damage for each buffer, since that buffer last held a
/// frame, and one for the kernel, since the frame on screen (R27). Every set
/// is bounded as `Region` bounds it.
class DamageTracker {
 public:
  /// Every buffer, and the kernel, start with the whole `screen` damaged.
  DamageTracker(std::size_t buffer_count, const PixelRect &screen);

  /// A change, which every buffer and the kernel must show.
  void Add(const Region &change);
  /// What buffer `index` must redraw.
  [[nodiscard]] const Region &ForBuffer(std::size_t index) const {
    return buffers_.at(index);
  }
  /// What the kernel must be told.
  [[nodiscard]] const Region &ForKernel() const { return kernel_; }
  /// Buffer `index` now holds the current state and is the frame on screen.
  void Drawn(std::size_t index);

 private:
  std::vector<Region> buffers_;
  Region kernel_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DAMAGE_H_
