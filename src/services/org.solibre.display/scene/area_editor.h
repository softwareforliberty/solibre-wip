// A text area's editing state (text-editor R5 to R9, Text keys, Area keys):
// the caret and the end of the selection that stays put, the horizontal place
// Up and Down keep, the undo steps, and the keys and typed text that turn
// them into edits. It holds no text: each call takes the current rope and the
// area's lines, and gives the edit it makes as an `AreaChange`, which the
// area's owner applies. An edit it can't hold changes nothing. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_AREA_EDITOR_H_
#define SOLIBRE_DISPLAY_SCENE_AREA_EDITOR_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "area_lines.h"
#include "caret_blink.h"
#include "drawing/geometry.h"
#include "press_counter.h"
#include "text_keys.h"
#include "text_rope.h"
#include "undo_history.h"

namespace solibre::display {

/// A rope's step text for the undo history: a rope slice, joined by sharing.
template <>
struct UndoText<scene::TextRope> {
  static std::size_t Size(const scene::TextRope &text) { return text.Size(); }
  static std::optional<scene::TextRope> Join(const scene::TextRope &first,
                                             const scene::TextRope &second) {
    auto joined = first.Replace(first.Size(), first.Size(), second);
    if (!joined) {
      return std::nullopt;
    }
    return *joined;
  }
};

/// An edit of the text: `[start, end)` of the text before became `inserted`,
/// and `text` is the text after, which the editor has built so that applying
/// the edit can't fail.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct AreaChange {
  std::size_t start = 0;
  std::size_t end = 0;
  scene::TextRope inserted;
  scene::TextRope text;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class AreaEditor {
 public:
  /// An editor at the start of a text, whose edits' memory comes from
  /// `allocator`, which outlives it.
  explicit AreaEditor(
      scene::RopeAllocator &allocator = scene::DefaultRopeAllocator())
      : allocator_(&allocator) {}

  /// A key of the Text keys and Area keys tables (R5, R8), at `now`
  /// microseconds. `shift` extends the selection from where it began; with
  /// a selection and none, a move collapses it, but Up and Page Up move from
  /// its start and Down and Page Down from its end. A page is `page` device
  /// pixels. Gives the edit a deletion, an undo or a redo makes.
  [[nodiscard]] std::optional<AreaChange> Key(TextCommand key, bool shift,
                                              std::int64_t now,
                                              const scene::TextRope &text,
                                              AreaLines &lines, double page);

  /// Text typed, Enter or Tab (R5): it replaces the selection and the caret
  /// goes after it; printable text typed one after another is one undo step
  /// (R8).
  [[nodiscard]] std::optional<AreaChange> Insert(std::string_view typed,
                                                 std::int64_t now,
                                                 const scene::TextRope &text);

  /// A left press at `at` (R6), `event_time` its microseconds by desktop
  /// R73's event times and `scale` the device pixels in a unit. The caret
  /// goes to the nearest boundary; with `shift` the selection extends to it.
  /// A press within 500 ms and 4 units of the last press has its count plus
  /// 1: 2 selects the segment under it and 3 or more its paragraph, its line
  /// break included. The button is then held until `Release`.
  void PressAt(const PointF &at, bool shift, std::int64_t event_time,
               double scale, AreaLines &lines);

  /// The pointer moves with the button held, to `at`, while the area shows
  /// `[view_top, view_top + view_height)` of its content: the selection runs
  /// from where the press began to the boundary nearest the point, as near
  /// as the shown lines. Above or below them, `AutoScroll` follows from the
  /// next 50 ms.
  void DragTo(const PointF &at, double view_top, double view_height,
              std::int64_t now, AreaLines &lines);

  /// A press at `at` that the worker only holds for the auto-scroll, while
  /// the app's text input places the caret (file-tracking R45).
  void Hold(const PointF &at);

  /// `DragTo` without moving the caret: the pointer is at `at`, and the
  /// auto-scroll is due when it is outside `[view_top, view_top +
  /// view_height)`.
  void Track(const PointF &at, double view_top, double view_height,
             std::int64_t now);

  /// Where the pointer lies, in the content, after the last `AutoScroll` gave
  /// its scroll: at the line the scroll made the first or last shown.
  [[nodiscard]] PointF AutoScrolledTo() const { return scrolled_to_; }

  /// The button is up.
  void Release();

  /// R6: while the button is held above or below the shown lines, every 50 ms
  /// one visual line of scroll, which it gives (negative above), extending the
  /// selection to the line the scroll makes the first or last shown. Nothing
  /// when none is due.
  [[nodiscard]] std::optional<double> AutoScroll(std::int64_t now,
                                                 double view_top,
                                                 double view_height,
                                                 AreaLines &lines);

  /// When `AutoScroll` next has a line to give.
  [[nodiscard]] std::optional<std::int64_t> NextDeadline() const {
    return holding_ ? next_scroll_ : std::nullopt;
  }

  /// R7: the scroll offset that shows the caret's whole visual line in
  /// `view_height`, moving the least from `offset`; nothing when it shows.
  [[nodiscard]] std::optional<double> Reveal(double offset, double view_height,
                                             AreaLines &lines) const;

  /// Joins the area's history to the toolkit's undo stack (toolkit-parts
  /// R51): from now it reports each step in `TakeEvents`.
  void JoinUndo(bool joins) { reports_.Join(joins); }
  [[nodiscard]] bool Joins() const { return reports_.Joins(); }

  /// Undoes or redoes the step with `serial` as the toolkit asked, giving the
  /// edit; nothing, and a `stale` report, when it isn't the top step.
  [[nodiscard]] std::optional<AreaChange> UndoSerial(
      std::uint32_t serial, bool redo, const scene::TextRope &text);

  /// The next typing starts a new step: always, or only while the last step
  /// has `serial`.
  void TextBreak() { history_.Break(); }
  void TextBreak(std::uint32_t serial) { history_.BreakIf(serial); }

  /// The reports since the last call, in order.
  [[nodiscard]] std::vector<TextStepEvent> TakeEvents() {
    return reports_.Take();
  }

  /// The caret's blink (toolkit-demo R28): as a field's.
  void TakeFocus(std::int64_t now) { blink_.TakeFocus(now); }
  void Touch(std::int64_t now) { blink_.Touch(now); }
  [[nodiscard]] bool CaretShown(std::int64_t now, bool focused) const {
    return blink_.Shown(now, focused);
  }
  [[nodiscard]] std::optional<std::int64_t> NextBlink(std::int64_t now,
                                                      bool focused) const {
    return blink_.NextChange(now, focused);
  }

  /// R10: the app set the text, so the caret is at its start, nothing is
  /// selected and no undo step is left.
  void TextSet();

  /// The caret and the selection's other end, set as a press sets them.
  void Select(std::size_t anchor, std::size_t caret);

  /// The caret, and the end of the selection that does not move, as bytes.
  [[nodiscard]] std::size_t Caret() const { return caret_; }
  [[nodiscard]] std::size_t Anchor() const { return anchor_; }

  /// The selected bytes, `[first, last)`, or nothing when none is.
  [[nodiscard]] std::optional<std::pair<std::size_t, std::size_t>> Selection()
      const;

 private:
  /// The text with `[start, end)` replaced by `inserted`, the caret after it
  /// at `caret`; nothing if the memory can't be had.
  [[nodiscard]] std::optional<AreaChange> Replace(const scene::TextRope &text,
                                                  std::size_t start,
                                                  std::size_t end,
                                                  scene::TextRope inserted,
                                                  std::int64_t now, bool typed);
  [[nodiscard]] std::optional<AreaChange> Delete(TextCommand key,
                                                 std::int64_t now,
                                                 const scene::TextRope &text,
                                                 AreaLines &lines);
  [[nodiscard]] std::optional<AreaChange> Step(bool undo,
                                               const scene::TextRope &text);
  /// Where a move key takes the caret from where it is.
  [[nodiscard]] std::size_t Target(TextCommand key, bool shift,
                                   AreaLines &lines, double page);
  [[nodiscard]] std::size_t Vertical(TextCommand key, bool shift,
                                     AreaLines &lines, double page);
  void Clamp(const scene::TextRope &text);

  scene::RopeAllocator *allocator_;
  std::size_t caret_ = 0;
  std::size_t anchor_ = 0;
  /// The caret's x that Up and Down keep, while they follow each other.
  std::optional<double> goal_;
  UndoHistory<scene::TextRope> history_;
  StepReports reports_;
  void ClearHistory() { reports_.Cleared(history_.Clear()); }
  [[nodiscard]] bool Fits(const UndoStep<scene::TextRope> &step, bool undo,
                          const scene::TextRope &text);
  [[nodiscard]] std::optional<AreaChange> Apply(
      const UndoStep<scene::TextRope> &step, bool undo,
      const scene::TextRope &text);
  PressCounter presses_;
  CaretBlink blink_;
  // A press holds the button until `Release`, at the last point it moved to,
  // and while that is out of the lines shown the time the next line scrolls.
  bool holding_ = false;
  PointF drag_;
  PointF scrolled_to_;
  std::optional<std::int64_t> next_scroll_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SCENE_AREA_EDITOR_H_
