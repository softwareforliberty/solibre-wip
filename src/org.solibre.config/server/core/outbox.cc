#include "outbox.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "core/protocol.h"

namespace solibre::config {

void Outbox::Refresh(Item &item) {
  bytes_ -= item.bytes.size();
  item.bytes = Encode(
      ServerMessage(Changed{.handle = item.handle, .changed = item.keys}));
  bytes_ += item.bytes.size();
}

void Outbox::PushReply(const ServerMessage &message) {
  Item item;
  item.bytes = Encode(message);
  bytes_ += item.bytes.size();
  items_.push_back(std::move(item));
}

void Outbox::PushChanged(std::uint32_t handle, std::vector<KeyValue> keys,
                         bool merge) {
  if (merge && !items_.empty() && items_.back().is_changed &&
      items_.back().handle == handle) {
    Item &last = items_.back();
    for (KeyValue &key : keys) {
      const auto held = std::ranges::find_if(
          last.keys,
          [&key](const KeyValue &old) { return old.path == key.path; });
      if (held != last.keys.end()) {
        held->value = std::move(key.value);
      } else {
        last.keys.push_back(std::move(key));
      }
    }
    Refresh(last);
    return;
  }
  Item item;
  item.is_changed = true;
  item.handle = handle;
  item.keys = std::move(keys);
  Refresh(item);
  items_.push_back(std::move(item));
}

std::span<const std::byte> Outbox::Front() const {
  return items_.front().bytes;
}

void Outbox::Pop() {
  bytes_ -= items_.front().bytes.size();
  items_.pop_front();
}

}  // namespace solibre::config
