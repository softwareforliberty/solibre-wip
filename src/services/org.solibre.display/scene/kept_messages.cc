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

namespace {

// The kinds counted together, which an app answers one a time: a pick, an
// undo it asked for and a pop-up's answer.
bool IsCounted(MessageKind kind) {
  return kind == MessageKind::kPicked || kind == MessageKind::kUndoAsked ||
         kind == MessageKind::kPopUpAnswer;
}

}  // namespace

bool KeptMessages::Keep(MessageKind kind, std::uint32_t item, bool redo,
                        std::uint32_t window) {
  const bool counted = IsCounted(kind);
  const auto held = static_cast<std::size_t>(
      std::ranges::count_if(kept_, [&](const KeptMessage &message) {
        return counted ? IsCounted(message.kind) : message.kind == kind;
      }));
  const bool room = counted ? held < kMaxKeptPicked : held == 0;
  if (room) {
    kept_.emplace_back(kind, counted ? item : 0, std::string{},
                       kind == MessageKind::kUndoAsked && redo,
                       kind == MessageKind::kPopUpAnswer ? window : 0);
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
