// What the worker keeps of a text area to draw and scroll it with no app
// (file-tracking R45): the caret and the selection the app last gave, the
// caret's blink, the scroll that shows the caret, and the held press whose
// drag scrolls the area every 50 ms. It edits nothing: the text, the caret
// and every edit are the toolkit's, which the app sends as `area-set`. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_DRAWING_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_DRAWING_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "drawing/geometry.h"
#include "scene/area_lines.h"
#include "scene/caret_blink.h"

namespace solibre::display {

class AreaDrawing {
 public:
  /// The caret and the selection's other end, as the app gave them.
  void Select(std::size_t anchor, std::size_t caret);

  /// The caret, and the end of the selection that does not move, as bytes.
  [[nodiscard]] std::size_t Caret() const { return caret_; }

  /// The selected bytes, `[first, last)`, or nothing when none is.
  [[nodiscard]] std::optional<std::pair<std::size_t, std::size_t>> Selection()
      const;

  /// A press at `at`, in the content, held until `Release`.
  void Hold(const PointF &at);

  /// The pointer is at `at` with the button held, while the area shows
  /// `[view_top, view_top + view_height)` of its content: the auto-scroll is
  /// due 50 ms after the pointer goes outside them, and stops when it comes
  /// back.
  void Track(const PointF &at, double view_top, double view_height,
             std::int64_t now);

  /// The button is up.
  void Release();

  /// While the button is held outside the shown lines, every 50 ms one
  /// visual line of scroll, which it gives (negative above), moving the caret
  /// to the line the scroll makes the first or last shown. Nothing when none
  /// is due.
  [[nodiscard]] std::optional<double> AutoScroll(std::int64_t now,
                                                 double view_top,
                                                 double view_height,
                                                 AreaLines &lines);

  /// Where the pointer lies, in the content, after the last `AutoScroll`.
  [[nodiscard]] PointF AutoScrolledTo() const { return scrolled_to_; }

  /// When `AutoScroll` next has a line to give.
  [[nodiscard]] std::optional<std::int64_t> NextDeadline() const {
    return holding_ ? next_scroll_ : std::nullopt;
  }

  /// The scroll offset that shows the caret's whole visual line in
  /// `view_height`, moving the least from `offset`; nothing when it shows.
  [[nodiscard]] std::optional<double> Reveal(double offset, double view_height,
                                             AreaLines &lines) const;

  /// The caret's blink, as a field's.
  void TakeFocus(std::int64_t now) { blink_.TakeFocus(now); }
  void Touch(std::int64_t now) { blink_.Touch(now); }
  [[nodiscard]] bool CaretShown(std::int64_t now, bool focused) const {
    return blink_.Shown(now, focused);
  }
  [[nodiscard]] std::optional<std::int64_t> NextBlink(std::int64_t now,
                                                      bool focused) const {
    return blink_.NextChange(now, focused);
  }

 private:
  std::size_t caret_ = 0;
  std::size_t anchor_ = 0;
  CaretBlink blink_;
  bool holding_ = false;
  PointF drag_;
  PointF scrolled_to_;
  std::optional<std::int64_t> next_scroll_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_DRAWING_H_
