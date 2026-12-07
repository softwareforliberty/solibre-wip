// A text area's editing state (text-editor R5 to R9, Text keys, Area keys):
// the caret and the end of the selection that stays put, the horizontal place
// Up and Down keep, the undo steps, and the keys and typed text that turn
// them into edits. It holds no text: each call takes the current rope and the
// area's lines, and gives the edit it makes as an `AreaChange`, which the
// area's owner applies. An edit it can't hold changes nothing. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_EDITOR_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_EDITOR_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "area_lines.h"
#include "scene/text_rope.h"
#include "text_keys.h"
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
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_EDITOR_H_
