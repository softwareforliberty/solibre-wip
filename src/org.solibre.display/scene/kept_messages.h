// The messages kept for an app that cannot take them (desktop R28): one each
// of `quit`, `reopen` and `settings`, and up to 32 `picked`, in the order they
// came. One policy, over a plain message kind and item id, for the worker's
// outbox and the core's sessions alike. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_KEPT_MESSAGES_H_
#define SOLIBRE_DISPLAY_SCENE_KEPT_MESSAGES_H_

#include <cstdint>
#include <vector>

namespace solibre::display::scene {

/// The app messages that wait for an app.
enum class MessageKind : std::uint8_t {
  kQuit,
  kReopen,
  kSettings,
  kPicked,
};

/// A kept message. `item` is the picked item's id, and 0 for the others.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that callers read.
struct KeptMessage {
  MessageKind kind = MessageKind::kQuit;
  std::uint32_t item = 0;
  friend bool operator==(const KeptMessage &, const KeptMessage &) = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What waits for one app.
class KeptMessages {
 public:
  /// Keeps a message after those kept. Returns false, keeping nothing, for a
  /// `quit`, `reopen` or `settings` already kept, and for a 33rd `picked`.
  [[nodiscard]] bool Keep(MessageKind kind, std::uint32_t item = 0);

  /// Gives everything kept, in the order it was kept, and keeps nothing.
  [[nodiscard]] std::vector<KeptMessage> Take();

  /// Whether nothing is kept.
  [[nodiscard]] bool Empty() const { return kept_.empty(); }

 private:
  std::vector<KeptMessage> kept_;
};

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_SCENE_KEPT_MESSAGES_H_
