#include "sheet_memory.h"

#include <cstddef>
#include <cstdlib>

namespace solibre::spreadsheet {

namespace {

class Heap final : public SheetMemory {
 public:
  void *Allocate(std::size_t bytes) override {
    // The heap is this port's one allocator.
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
    return bytes == 0 ? nullptr : std::malloc(bytes);
  }
  void Free(void *memory, std::size_t /*bytes*/) override {
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
    std::free(memory);
  }
};

}  // namespace

SheetMemory &HeapMemory() {
  static Heap heap;
  return heap;
}

}  // namespace solibre::spreadsheet
