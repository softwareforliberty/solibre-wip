// A text area's editing state (text-editor R5 to R9, Text keys, Area keys):
// the caret and the end of the selection that stays put, the horizontal place
// Up and Down keep, and the keys and typed text that turn them into edits. It
// holds no text: each call takes the current rope and the area's lines, and
// gives the edit it makes as an `AreaChange`, which the area's owner applies.
// An edit it can't hold changes nothing. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_AREA_EDITOR_H_
#define SOLIBRE_TOOLKIT_CORE_AREA_EDITOR_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "drawing/geometry.h"
#include "press_counter.h"
#include "scene/area_lines.h"
#include "scene/text_rope.h"
#include "text_keys.h"

namespace solibre::display {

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

  /// A key of the Text keys and Area keys tables (R5, R8). `shift` extends
  /// the selection from where it began; with a selection and none, a move
  /// collapses it, but Up and Page Up move from its start and Down and Page
  /// Down from its end. A page is `page` device pixels. Gives the edit a
  /// deletion makes; Undo and Redo do nothing, as the undo stack undoes (R8).
  [[nodiscard]] std::optional<AreaChange> Key(TextCommand key, bool shift,
                                              const scene::TextRope &text,
                                              AreaLines &lines, double page);

  /// Text typed, Enter or Tab (R5): it replaces the selection and the caret
  /// goes after it.
  [[nodiscard]] std::optional<AreaChange> Insert(std::string_view typed,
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
  /// as the shown lines. The worker scrolls above or below them (R6).
  void DragTo(const PointF &at, double view_top, double view_height,
              AreaLines &lines);

  /// The button is up.
  void Release();

  /// R10: the app set the text, so the caret is at its start and nothing is
  /// selected.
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
                                                  scene::TextRope inserted);
  [[nodiscard]] std::optional<AreaChange> Delete(TextCommand key,
                                                 const scene::TextRope &text,
                                                 AreaLines &lines);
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
  PressCounter presses_;
  // A press holds the button until `Release`.
  bool holding_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_TOOLKIT_CORE_AREA_EDITOR_H_
