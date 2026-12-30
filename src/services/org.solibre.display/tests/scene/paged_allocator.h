// An allocator for tests, whose large blocks can be made unreadable, so that
// a read of one ends the test.
#ifndef SOLIBRE_DISPLAY_TESTS_SCENE_PAGED_ALLOCATOR_H_
#define SOLIBRE_DISPLAY_TESTS_SCENE_PAGED_ALLOCATOR_H_

#include <sys/mman.h>

#include <cstddef>
#include <new>
#include <vector>

#include "scene/text_rope.h"

namespace solibre::display::scene {

/// An allocator whose large blocks are pages of their own, so that a test can
/// take the right to read them away.
class PagedAllocator : public RopeAllocator {
 public:
  /// The size from which a block is pages of its own.
  static constexpr std::size_t kPagedFrom = std::size_t{64} * 1024;

  struct Region {
    void *start;
    std::size_t bytes;
  };

  void *Allocate(std::size_t bytes) override {
    if (bytes < kPagedFrom) {
      return ::operator new(bytes);
    }
    void *memory = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE,
                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    regions_.push_back({.start = memory, .bytes = bytes});
    return memory;
  }
  void Deallocate(void *memory, std::size_t bytes) override {
    if (bytes < kPagedFrom) {
      ::operator delete(memory);
    } else {
      ::munmap(memory, bytes);
    }
  }

  /// Takes the right to read from every region but those holding one of
  /// `inside`.
  void ProtectAllBut(const std::vector<const void *> &inside) const {
    for (const Region &region : regions_) {
      const auto *begin = static_cast<const char *>(region.start);
      bool holds = false;
      for (const void *address : inside) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        holds = holds || (address >= begin && address < begin + region.bytes);
      }
      ::mprotect(region.start, region.bytes, holds ? PROT_READ : PROT_NONE);
    }
  }
  void UnprotectAll() const {
    for (const Region &region : regions_) {
      ::mprotect(region.start, region.bytes, PROT_READ | PROT_WRITE);
    }
  }

 private:
  std::vector<Region> regions_;
};

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_TESTS_SCENE_PAGED_ALLOCATOR_H_
