// The messages kept for an app that cannot take them (desktop R28): one each
// of `quit`, `reopen` and `settings`, up to 32 `picked` and up to 8 `open`s
// with their paths (text-editor R15), in the order they came. One policy, over
// a plain message kind and item id, for the worker's outbox and the core's
// sessions alike. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_KEPT_MESSAGES_H_
#define SOLIBRE_DISPLAY_SCENE_KEPT_MESSAGES_H_

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace solibre::display::scene {

/// The app messages that wait for an app.
enum class MessageKind : std::uint8_t {
  kQuit,
  kReopen,
  kSettings,
  kPicked,
  kOpen,
  kAbout,
  kUndoAsked,
  kPopUpAnswer,
};

/// A kept message. `item` is the picked item's id, an `undo-asked`'s window or
/// a `pop-up-answer`'s item (0 for none), and 0 for the others; `window` is a
/// `pop-up-answer`'s pop-up; `redo` is an `undo-asked`'s; `path` is an
/// `open`'s, and empty for the others.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that callers read.
struct KeptMessage {
  KeptMessage() = default;
  // NOLINTNEXTLINE(google-explicit-constructor,hicpp-explicit-conversions)
  KeptMessage(MessageKind of, std::uint32_t picked = 0, std::string opened = {},
              bool again = false, std::uint32_t pop_up = 0)
      : kind(of),
        item(picked),
        window(pop_up),
        redo(again),
        path(std::move(opened)) {}

  MessageKind kind = MessageKind::kQuit;
  std::uint32_t item = 0;
  std::uint32_t window = 0;
  bool redo = false;
  std::string path;
  friend bool operator==(const KeptMessage &, const KeptMessage &) = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Whether the path may be opened (text-editor R14): absolute, and 1 to 4,095
/// bytes.
[[nodiscard]] bool IsOpenablePath(std::string_view path);

/// What waits for one app.
class KeptMessages {
 public:
  /// Keeps a message after those kept. Returns false, keeping nothing, for a
  /// `quit`, `reopen`, `settings` or `about` already kept, and for a 33rd
  /// `picked`, `undo-asked` or `pop-up-answer` (counted together); `item` and
  /// `redo` are the `picked`'s item, or the `undo-asked`'s window and whether
  /// it redoes, or the `pop-up-answer`'s item, whose pop-up is `window`.
  [[nodiscard]] bool Keep(MessageKind kind, std::uint32_t item = 0,
                          bool redo = false, std::uint32_t window = 0);

  /// Keeps an `open` of `path` after those kept. Returns false, keeping
  /// nothing, for a 9th.
  [[nodiscard]] bool KeepOpen(std::string path);

  /// Drops every `open` kept, and nothing else.
  void DropOpens();

  /// Gives everything kept, in the order it was kept, and keeps nothing.
  [[nodiscard]] std::vector<KeptMessage> Take();

  /// The oldest message kept, or none.
  [[nodiscard]] const KeptMessage *Front() const {
    return kept_.empty() ? nullptr : &kept_.front();
  }

  /// Drops the oldest message kept, which was sent.
  void Pop();

  /// Whether an `open` is kept.
  [[nodiscard]] bool HasOpen() const;

  /// Whether nothing is kept.
  [[nodiscard]] bool Empty() const { return kept_.empty(); }

 private:
  std::vector<KeptMessage> kept_;
};

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_SCENE_KEPT_MESSAGES_H_
