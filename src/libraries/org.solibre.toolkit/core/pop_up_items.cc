#include "pop_up_items.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>

#include "display_text.h"
#include "memory_room.h"
#include "protocol/app.h"

namespace solibre::toolkit::detail {
namespace {

namespace app = display::protocol::app;

constexpr std::size_t kMostTitleBytes = 64;
constexpr std::size_t kMostShortcutBytes = 16;

}  // namespace

std::expected<void, Error> PopUpItems::AddItem(std::string title,
                                               std::string shortcut) {
  if (title.empty() || title.size() > kMostTitleBytes ||
      shortcut.size() > kMostShortcutBytes || !IsDisplayText(title) ||
      !IsDisplayText(shortcut)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Add(
      app::MenuItem{.item = static_cast<std::uint32_t>(entries_.size() + 1),
                    .title = std::move(title),
                    .enabled = true,
                    .shortcut = std::move(shortcut)});
}

std::expected<void, Error> PopUpItems::AddSeparator() {
  return Add(
      app::MenuItem{.item = 0, .title = {}, .enabled = true, .shortcut = {}});
}

std::expected<void, Error> PopUpItems::SetChecked(std::size_t index,
                                                  bool checked) {
  if (index >= entries_.size() || entries_.at(index).wire.item == 0) {
    return std::unexpected(Error::kOutOfRange);
  }
  entries_.at(index).wire.checkable = true;
  entries_.at(index).wire.checked = checked;
  return {};
}

std::expected<void, Error> PopUpItems::SetEnabled(std::size_t index,
                                                  bool enabled) {
  if (index >= entries_.size() || entries_.at(index).wire.item == 0) {
    return std::unexpected(Error::kOutOfRange);
  }
  entries_.at(index).wire.enabled = enabled;
  return {};
}

std::expected<std::vector<app::MenuItem>, Error> PopUpItems::Wire() const {
  if (entries_.empty()) {
    return std::unexpected(Error::kOutOfRange);
  }
  std::vector<app::MenuItem> wire;
  wire.reserve(entries_.size());
  for (const Entry &entry : entries_) {
    wire.push_back(entry.wire);
  }
  return wire;
}

std::optional<std::size_t> PopUpItems::IndexOf(std::uint32_t id) const {
  if (id == 0 || id > entries_.size() || entries_.at(id - 1).wire.item != id) {
    return std::nullopt;
  }
  return id - 1;
}

std::expected<void, Error> PopUpItems::Add(app::MenuItem entry) {
  auto room = MemoryRoom::Take(
      *memory_, sizeof(Entry) + entry.title.size() + entry.shortcut.size());
  if (!room) {
    return std::unexpected(room.error());
  }
  entries_.push_back(Entry{.wire = std::move(entry), .room = *std::move(room)});
  return {};
}

}  // namespace solibre::toolkit::detail
