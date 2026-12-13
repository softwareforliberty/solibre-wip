#include "kept_messages.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Our own header, which is not the C library's.
#include "limits.h"  // NOLINT(modernize-deprecated-headers)

namespace solibre::display::scene {

bool IsOpenablePath(std::string_view path) {
  return !path.empty() && path.size() <= kMaxOpenPathBytes &&
         path.front() == '/';
}

bool KeptMessages::KeepOpen(std::string path) {
  const auto held = static_cast<std::size_t>(
      std::ranges::count_if(kept_, [](const KeptMessage &message) {
        return message.kind == MessageKind::kOpen;
      }));
  const bool room = held < kMaxKeptOpens;
  if (room) {
    kept_.emplace_back(MessageKind::kOpen, 0, std::move(path));
  }
  return room;
}

bool KeptMessages::HasOpen() const {
  return std::ranges::any_of(kept_, [](const KeptMessage &message) {
    return message.kind == MessageKind::kOpen;
  });
}

void KeptMessages::DropOpens() {
  std::erase_if(kept_, [](const KeptMessage &message) {
    return message.kind == MessageKind::kOpen;
  });
}

bool KeptMessages::Keep(MessageKind kind, std::uint32_t item) {
  const auto same_kind = [kind](const KeptMessage &message) {
    return message.kind == kind;
  };
  const auto held =
      static_cast<std::size_t>(std::ranges::count_if(kept_, same_kind));
  const bool room =
      kind == MessageKind::kPicked ? held < kMaxKeptPicked : held == 0;
  if (room) {
    kept_.emplace_back(kind, kind == MessageKind::kPicked ? item : 0);
  }
  return room;
}

void KeptMessages::Pop() {
  if (!kept_.empty()) {
    kept_.erase(kept_.begin());
  }
}

std::vector<KeptMessage> KeptMessages::Take() {
  return std::exchange(kept_, {});
}

}  // namespace solibre::display::scene
