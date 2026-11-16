#include "sys/buffers.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <utility>

#include "core/scene_tree.h"
#include "core/window_buffers.h"
#include "drawing/draw_list.h"
#include "protocol/worker.h"
#include "shared/sealed.h"

namespace solibre::display {

namespace {

constexpr int kBytesPerPixel = sizeof(std::uint32_t);

}  // namespace

std::expected<BufferId, int> Buffers::Make(int width, int height) {
  const std::size_t pixels =
      static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  auto memory = MakeSealed(pixels * sizeof(std::uint32_t));
  if (!memory) {
    return std::unexpected(memory.error());
  }
  // The mapping is page-aligned, which a pixel needs.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  auto *data = reinterpret_cast<std::uint32_t *>(memory->mapping.Data());
  const PixelTarget target{
      .pixels = std::span<std::uint32_t>(data, pixels),
      .width = width,
      .height = height,
      .stride = width,
  };
  const BufferId id = next_++;
  held_.emplace(id, Held{.memory = *std::move(memory), .target = target});
  return id;
}

void Buffers::Send(BufferId id, WindowId window) {
  const auto found = held_.find(id);
  if (found == held_.end()) {
    return;
  }
  const Held &held = found->second;
  const protocol::worker::BufferOut message{
      .window = window,
      .buffer = id,
      .pixels = {.fd = held.memory.fd.Get(),
                 .bytes =
                     static_cast<std::uint32_t>(held.memory.mapping.Size())},
      .width = static_cast<std::uint32_t>(held.target.width),
      .height = static_cast<std::uint32_t>(held.target.height),
      .stride = static_cast<std::uint32_t>(held.target.width * kBytesPerPixel),
  };
  if (auto encoded = protocol::worker::Encode(message)) {
    core_->Send(*encoded);
  }
}

void Buffers::Drop(BufferId id) { held_.erase(id); }

PixelTarget *Buffers::Target(BufferId id) {
  const auto found = held_.find(id);
  return found == held_.end() ? nullptr : &found->second.target;
}

}  // namespace solibre::display
