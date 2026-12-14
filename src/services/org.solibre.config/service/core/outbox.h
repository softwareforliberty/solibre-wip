// The messages held for one connection, in order (R46). Pure; no system
// call.
#ifndef SOLIBRE_CONFIG_SERVICE_CORE_OUTBOX_H_
#define SOLIBRE_CONFIG_SERVICE_CORE_OUTBOX_H_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <span>
#include <vector>

#include "core/protocol.h"

namespace solibre::config {

class Outbox {
 public:
  /// A connection holding more replies than this, or more bytes of messages,
  /// is ended (R46).
  static constexpr std::size_t kMaxHeld = 64;
  static constexpr std::size_t kMaxBytes = std::size_t{256} * 1024;

  /// Holds a reply, which is never merged.
  void PushReply(const ServiceMessage &message);

  /// Holds a `changed`. With `merge`, and a `changed` of the same handle held
  /// with no reply after it, the keys go into it, each keeping its latest
  /// value, so a connection that can't take messages holds one event for each
  /// config, not one for each write (R46).
  void PushChanged(std::uint32_t handle, std::vector<KeyValue> keys,
                   bool merge);

  /// The first message held, encoded. Not valid once the outbox is empty.
  [[nodiscard]] std::span<const std::byte> Front() const;
  [[nodiscard]] bool Empty() const { return items_.empty(); }
  void Pop();

  /// Every message held, the replies and the change events.
  [[nodiscard]] std::size_t Held() const { return items_.size(); }
  [[nodiscard]] std::size_t Bytes() const { return bytes_; }
  /// Whether it holds more than a connection may (R46): change events count
  /// by their bytes only.
  [[nodiscard]] bool Overfull() const {
    return replies_ > kMaxHeld || bytes_ > kMaxBytes;
  }

 private:
  // Plain values: their members are their interface.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  struct Item {
    bool is_changed = false;
    std::uint32_t handle = 0;
    std::vector<KeyValue> keys;
    /// The message as it goes on the wire, kept so it is made once.
    std::vector<std::byte> bytes;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  /// Encodes a `changed` item again, after its keys changed.
  void Refresh(Item &item);

  std::deque<Item> items_;
  std::size_t bytes_ = 0;
  std::size_t replies_ = 0;
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_CORE_OUTBOX_H_
