// What the worker keeps of a single-line field to draw it with no app
// (file-tracking R45): the caret and the selection the app last gave, the
// caret's blink, and the sideways scroll that keeps the caret in the box. It
// edits nothing: the text, the caret and every edit are the toolkit's, which
// the app sends as `set-field-text`. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FIELD_DRAWING_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FIELD_DRAWING_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "scene/caret_blink.h"
#include "scene/text_layout.h"

namespace solibre::display {

class FieldDrawing {
 public:
  /// A drawing of a field whose text ends at byte `end`: the caret there and
  /// no selection.
  explicit FieldDrawing(std::size_t end = 0) : caret_(end), anchor_(end) {}

  /// The caret and the selection's other end, as the app gave them.
  void Select(std::size_t caret, std::size_t anchor);

  /// The app set the text, which ends at byte `end`: the caret goes there and
  /// nothing is selected.
  void TextSet(std::size_t end);

  /// The text changed under the drawing: caret and anchor stay where they
  /// were when the layout has a boundary there, else go to the nearest one
  /// before.
  void Settle(const TextLayout &layout);

  // jscpd:ignore-start (the same reads as an area's drawing, over its own
  // state)
  /// The caret, and the end of the selection that does not move, as bytes.
  [[nodiscard]] std::size_t Caret() const { return caret_; }

  /// The selected bytes, `[first, last)`, or nothing when none is.
  [[nodiscard]] std::optional<std::pair<std::size_t, std::size_t>> Selection()
      const;
  // jscpd:ignore-end

  /// The sideways scroll, in device pixels, after moving it the least that
  /// keeps the caret inside `inner_width` device pixels (R33).
  [[nodiscard]] double Scroll(const TextLayout &layout, double inner_width);

  // jscpd:ignore-start (the same blink as an area's drawing, over its own
  // state)
  /// The caret's blink, as an area's.
  void TakeFocus(std::int64_t now) { blink_.TakeFocus(now); }
  void Touch(std::int64_t now) { blink_.Touch(now); }
  [[nodiscard]] bool CaretShown(std::int64_t now, bool focused) const {
    return blink_.Shown(now, focused);
  }
  [[nodiscard]] std::optional<std::int64_t> NextBlink(std::int64_t now,
                                                      bool focused) const {
    return blink_.NextChange(now, focused);
  }
  // jscpd:ignore-end

 private:
  std::size_t caret_ = 0;
  std::size_t anchor_ = 0;
  double scroll_ = 0;
  CaretBlink blink_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FIELD_DRAWING_H_
