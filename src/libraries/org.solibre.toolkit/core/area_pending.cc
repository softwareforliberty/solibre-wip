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
  changes_.push_back(Change{.serial = serial,
                            .after = after,
                            .before = std::move(before),
                            .start = start,
                            .end = end,
                            .inserted = inserted});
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
  Refusal refusal{.text = std::move(found->before), .serial = found->after};
  changes_.erase(found, changes_.end());
  return refusal;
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
