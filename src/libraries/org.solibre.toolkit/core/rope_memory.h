// A rope's allocator over the memory port (toolkit-parts R58, ADR 0026): the
// nodes and bytes of a `TextRope` come from the port the toolkit's internals
// share, so a port that can't give memory is a rope that isn't built. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_ROPE_MEMORY_H_
#define SOLIBRE_TOOLKIT_CORE_ROPE_MEMORY_H_

#include <cstddef>

#include <solibre/memory/memory.h>

#include "scene/text_rope.h"

namespace solibre::toolkit::detail {

/// A `RopeAllocator` giving what its port gives. The port, and this, outlive
/// every rope made through it.
class RopeMemory final : public display::scene::RopeAllocator {
 public:
  explicit RopeMemory(memory::MemoryPort &port) : port_(&port) {}

  /// The port's block, or null when it gives none.
  [[nodiscard]] void *Allocate(std::size_t bytes) override {
    return port_->Allocate(bytes).value_or(nullptr);
  }
  void Deallocate(void *memory, std::size_t bytes) override {
    port_->Free(memory, bytes);
  }

 private:
  memory::MemoryPort *port_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_ROPE_MEMORY_H_
