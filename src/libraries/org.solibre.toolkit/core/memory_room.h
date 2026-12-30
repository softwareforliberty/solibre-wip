// Room the memory port gave for an entry a model holds, given back when the
// entry goes (file-tracking R42). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_MEMORY_ROOM_H_
#define SOLIBRE_TOOLKIT_CORE_MEMORY_ROOM_H_

#include <cstddef>
#include <expected>
#include <optional>
#include <utility>

#include <solibre/memory/memory.h>
#include <solibre/toolkit/error.h>

namespace solibre::toolkit::detail {

class MemoryRoom {
 public:
  /// Takes room for `bytes` from `port`: `Error::kNoMemory` when it has none.
  [[nodiscard]] static std::expected<MemoryRoom, Error> Take(
      memory::MemoryPort &port, std::size_t bytes) {
    const auto block = port.Allocate(bytes);
    if (!block) {
      return std::unexpected(Error::kNoMemory);
    }
    return MemoryRoom(port, *block, bytes);
  }

  MemoryRoom() = default;
  MemoryRoom(const MemoryRoom &) = delete;
  MemoryRoom &operator=(const MemoryRoom &) = delete;
  MemoryRoom(MemoryRoom &&other) noexcept
      : held_(std::exchange(other.held_, {})) {}
  MemoryRoom &operator=(MemoryRoom &&other) noexcept {
    if (this != &other) {
      Release();
      held_ = std::exchange(other.held_, {});
    }
    return *this;
  }
  ~MemoryRoom() { Release(); }

 private:
  struct Held {
    memory::MemoryPort *port;
    void *block;
    std::size_t bytes;
  };
  MemoryRoom(memory::MemoryPort &port, void *block, std::size_t bytes)
      : held_(Held{.port = &port, .block = block, .bytes = bytes}) {}
  void Release() {
    if (held_) {
      held_->port->Free(held_->block, held_->bytes);
      held_.reset();
    }
  }
  std::optional<Held> held_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_MEMORY_ROOM_H_
