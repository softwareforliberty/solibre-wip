#include "damage.h"

#include <cstddef>

#include "geometry.h"

namespace solibre::display {

DamageTracker::DamageTracker(std::size_t buffer_count, const PixelRect &screen)
    : buffers_(buffer_count, Region(screen)), kernel_(screen) {}

void DamageTracker::Add(const Region &change) {
  for (Region &buffer : buffers_) {
    buffer.Add(change);
  }
  kernel_.Add(change);
}

void DamageTracker::Drawn(std::size_t index) {
  buffers_.at(index) = Region();
  kernel_ = Region();
}

}  // namespace solibre::display
