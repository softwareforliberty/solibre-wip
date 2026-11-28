#include "kept_messages.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

// Our own header, which is not the C library's.
#include "limits.h"  // NOLINT(modernize-deprecated-headers)

namespace solibre::display::scene {

bool KeptMessages::Keep(MessageKind kind, std::uint32_t item) {
  const auto same_kind = [kind](const KeptMessage &message) {
    return message.kind == kind;
  };
  const auto held =
      static_cast<std::size_t>(std::ranges::count_if(kept_, same_kind));
  const bool room =
      kind == MessageKind::kPicked ? held < kMaxKeptPicked : held == 0;
  if (room) {
    kept_.push_back({kind, kind == MessageKind::kPicked ? item : 0});
  }
  return room;
}

std::vector<KeptMessage> KeptMessages::Take() {
  return std::exchange(kept_, {});
}

}  // namespace solibre::display::scene
