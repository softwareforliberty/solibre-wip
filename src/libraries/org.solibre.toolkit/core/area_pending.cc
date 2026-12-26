#include "area_pending.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "scene/text_rope.h"

namespace solibre::toolkit::detail {

void AreaPending::Changed(std::uint32_t serial, std::uint32_t after,
                          display::scene::TextRope before, std::size_t start,
                          std::size_t end, std::size_t inserted) {
  changes_.push_back(
      Change{serial, after, std::move(before), start, end, inserted});
}

void AreaPending::Set(std::uint32_t serial) {
  while (!changes_.empty() && changes_.front().serial <= serial) {
    changes_.pop_front();
  }
}

std::optional<AreaPending::Refusal> AreaPending::Refused(std::uint32_t serial) {
  const auto found = std::ranges::find(changes_, serial, &Change::serial);
  if (found == changes_.end()) {
    return std::nullopt;
  }
  Refusal refusal{std::move(found->before), found->after};
  changes_.erase(found, changes_.end());
  return refusal;
}

std::optional<display::scene::TextRope> AreaPending::TextAt(
    std::uint32_t serial) const {
  const auto found = std::ranges::find(changes_, serial, &Change::after);
  if (found == changes_.end()) {
    return std::nullopt;
  }
  return found->before;
}

std::size_t AreaPending::MapForward(std::uint32_t serial,
                                    std::size_t offset) const {
  for (const Change &change : changes_) {
    if (change.after < serial) {
      continue;
    }
    if (offset >= change.end) {
      offset = offset - (change.end - change.start) + change.inserted;
    } else if (offset > change.start) {
      offset = change.start;
    }
  }
  return offset;
}

}  // namespace solibre::toolkit::detail
