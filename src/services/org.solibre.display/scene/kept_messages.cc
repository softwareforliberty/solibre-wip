#include "kept_messages.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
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

namespace {

bool IsCaretOf(const KeptMessage &message, std::uint32_t window,
               std::uint32_t node) {
  return message.kind == MessageKind::kAreaCaret && message.window == window &&
         message.caret.node == node;
}

}  // namespace

std::vector<std::size_t> KeptMessages::EraseWhere(
    const std::function<bool(const KeptMessage &)> &doomed) {
  std::vector<std::size_t> places;
  std::vector<KeptMessage> remaining;
  remaining.reserve(kept_.size());
  for (std::size_t place = 0; place < kept_.size(); ++place) {
    if (doomed(kept_.at(place))) {
      places.push_back(place);
    } else {
      remaining.push_back(std::move(kept_.at(place)));
    }
  }
  kept_ = std::move(remaining);
  return places;
}

std::vector<std::size_t> KeptMessages::KeepAreaCaret(std::uint32_t window,
                                                     const KeptCaret &caret) {
  std::vector<std::size_t> places = DropCaret(window, caret.node);
  if (places.empty()) {
    const auto held = static_cast<std::size_t>(
        std::ranges::count_if(kept_, [](const KeptMessage &message) {
          return message.kind == MessageKind::kAreaCaret;
        }));
    if (held >= kMaxKeptCarets) {
      // The oldest caret goes: the first of its kind kept.
      const auto oldest =
          std::ranges::find_if(kept_, [](const KeptMessage &message) {
            return message.kind == MessageKind::kAreaCaret;
          });
      places.push_back(static_cast<std::size_t>(oldest - kept_.begin()));
      kept_.erase(oldest);
    }
  }
  KeptMessage message{MessageKind::kAreaCaret, 0, {}, false, window};
  message.caret = caret;
  kept_.push_back(std::move(message));
  return places;
}

std::vector<std::size_t> KeptMessages::DropCarets(std::uint32_t window) {
  return EraseWhere([window](const KeptMessage &message) {
    return message.kind == MessageKind::kAreaCaret && message.window == window;
  });
}

std::vector<std::size_t> KeptMessages::DropCaret(std::uint32_t window,
                                                 std::uint32_t node) {
  return EraseWhere([window, node](const KeptMessage &message) {
    return IsCaretOf(message, window, node);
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
