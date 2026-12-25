// The messages kept for an app that cannot take them (desktop R28): one each
// of `quit`, `reopen` and `settings`, up to 32 `picked` and up to 8 `open`s
// with their paths (text-editor R15), in the order they came. One policy, over
// a plain message kind and item id, for the worker's outbox and the core's
// sessions alike. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_KEPT_MESSAGES_H_
#define SOLIBRE_DISPLAY_SCENE_KEPT_MESSAGES_H_

#include <cstddef>
#include <cstdint>
#include <functional>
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
  /// A text area's caret report (toolkit-polish R44): the latest per area.
  kAreaCaret,
};

/// A text area's caret by R44's units, as the report carries it.
struct KeptCaret {
  std::uint32_t node = 0;
  std::uint64_t line = 1;
  std::uint64_t column = 1;
  std::uint64_t selected = 0;
  std::uint64_t lines = 1;
  friend bool operator==(const KeptCaret &, const KeptCaret &) = default;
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
  /// An `area-caret`'s area (with `window`) and report.
  KeptCaret caret;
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

  /// Keeps an `area-caret` of text area `caret.node` of `window` after those
  /// kept, replacing the one kept for that area. A caret is always kept, one
  /// per area, and at most `kMaxKeptCarets` of them: when that many are kept
  /// for other areas, the oldest goes. Returns the places the carets it
  /// dropped held among the messages kept before the call, oldest first, so
  /// a queue that holds a place for each message can free them.
  std::vector<std::size_t> KeepAreaCaret(std::uint32_t window,
                                         const KeptCaret &caret);

  /// Drops every caret kept for `window`, as KeepAreaCaret does: the places
  /// they held, oldest first.
  std::vector<std::size_t> DropCarets(std::uint32_t window);

  /// Drops the caret kept for text area `node` of `window`, if any: the place
  /// it held, or none.
  std::vector<std::size_t> DropCaret(std::uint32_t window, std::uint32_t node);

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
  /// Drops each message `doomed` says yes to: the places they held.
  std::vector<std::size_t> EraseWhere(
      const std::function<bool(const KeptMessage &)> &doomed);

  std::vector<KeptMessage> kept_;
};

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_SCENE_KEPT_MESSAGES_H_
