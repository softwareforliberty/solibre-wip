// How a menu taller than its room scrolls (file-tracking R43): the room it
// has, the arrow rows at its ends, the 50 ms steps while the pointer rests on
// one, and the wheel's moves, all kept within the menu's ends. Pure: times
// are the caller's, in microseconds.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_MENU_SCROLL_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_MENU_SCROLL_H_

#include <cstdint>
#include <optional>

namespace solibre::display {

class MenuScroll {
 public:
  /// A menu whose items, with the padding round them, are `content` high,
  /// in a room `room` high.
  MenuScroll(double content, double room) : content_(content), room_(room) {}

  /// The menu's height: its content when that fits, else its room.
  [[nodiscard]] double Height() const;

  /// How far the items are scrolled: the content above the shown items.
  [[nodiscard]] double Offset() const { return offset_; }

  /// A wheel or finger scroll over the menu by `dy` (positive moves the items
  /// up, showing those below), kept within the menu's ends.
  void Wheel(double dy);

  /// An arrow row.
  enum class Arrow { kNone, kAbove, kBelow };

  /// The pointer is on `on` at `now`: the steps are due every 50 ms from
  /// now, while it stays there. An arrow row that doesn't show counts as
  /// `kNone`.
  void Rest(Arrow on, std::int64_t now);

  /// Moves the items one item's height toward the arrow row the pointer
  /// rests on when a step is due at `now`, which `NextDeadline` gave, and
  /// says whether it did. The row goes, and the steps stop, once the first or
  /// last item shows whole.
  [[nodiscard]] bool Step(std::int64_t now);

  /// When the next step is due; nothing when the pointer rests on no arrow.
  [[nodiscard]] std::optional<std::int64_t> NextDeadline() const;

  /// Whether the `▲` row shows: items lie above the shown ones.
  [[nodiscard]] bool ArrowAbove() const;

  /// Whether the `▼` row shows: items lie below the shown ones.
  [[nodiscard]] bool ArrowBelow() const;

 private:
  [[nodiscard]] double Last() const;

  double content_;
  double room_;
  double offset_ = 0;
  Arrow resting_ = Arrow::kNone;
  std::optional<std::int64_t> next_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_MENU_SCROLL_H_
