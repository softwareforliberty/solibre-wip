#include "window_buffers.h"

#include <cstddef>
#include <optional>

#include "drawing/geometry.h"

namespace solibre::display {

WindowBuffers::WindowBuffers(const PixelRect &size)
    : size_(size), damage_(kSlots, size) {}

void WindowBuffers::Give(std::size_t slot, BufferId id) {
  slots_.at(slot) = Slot{id, false, 0};
  damage_.Add(Region(size_));
}

std::optional<std::size_t> WindowBuffers::Pick() const {
  std::optional<std::size_t> picked;
  for (std::size_t slot = 0; slot < kSlots; ++slot) {
    const Slot &candidate = slots_.at(slot);
    if (candidate.id == 0 || candidate.held) {
      continue;
    }
    if (!picked || candidate.frame < slots_.at(*picked).frame) {
      picked = slot;
    }
  }
  return picked;
}

void WindowBuffers::Held(std::size_t slot) {
  slots_.at(slot).held = true;
  slots_.at(slot).frame = ++frames_;
  damage_.Drawn(slot);
}

bool WindowBuffers::Release(BufferId id) {
  for (Slot &slot : slots_) {
    if (slot.id == id && slot.held) {
      slot.held = false;
      return true;
    }
  }
  return false;
}

void WindowBuffers::ReleaseAll() {
  for (Slot &slot : slots_) {
    slot.held = false;
  }
}

}  // namespace solibre::display
